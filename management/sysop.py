#!/usr/bin/env python3
"""SYSOP conversation relay for LOC SHELL.

A small password-protected IRC server that LOC SHELL's SYSOP view connects
to, plus a built-in SYSOP bot that hands each request to a local agent
(Claude Code by default) and posts its replies.  The relay only carries
chat: the agent still does all work through dosctl, FTP and the job system.

  python3 management/sysop.py init      write ~/.local/share/locshell/sysop.json
  python3 management/sysop.py cfg       print C:\\LOCSHELL\\SYSOP.CFG for GREENTREE
  python3 management/sysop.py serve     run the relay and the bridge

The conversation, with each agent step and how each request ended, is kept in
~/.local/share/locshell/sysop/conversation-YYYY-MM-DD.log; history.jsonl lets
LOC SHELL fill its scrollback after a restart of either side.

Standard library only.
"""
import argparse, asyncio, collections, json, os, secrets, shutil, signal, socket, sys, time
from pathlib import Path

HOME = Path(os.environ.get('LOCSHELL_HOME', Path.home() / '.local/share/locshell'))
CONFIG = HOME / 'sysop.json'
REPO = Path(__file__).resolve().parents[1]
SERVER = 'sysop.locshell'
READ_ONLY = ('status', 'result', 'jobs', 'history', 'inventory', 'machine', 'get', 'recipes')
LOOK_TOOLS = ['Read', 'Glob', 'Grep'] + ['Bash(python3 management/dosctl.py %s%s:*)' % (j, c)
                                         for c in READ_ONLY for j in ('', '--json ')]
ACT_TOOLS = ['Read', 'Glob', 'Grep', 'Edit', 'Write', 'Bash']
ROLE = """You are SYSOP, answering a person typing in the SYSOP Conversation view of LOC SHELL on GREENTREE, a 386SX-16 DOS PC. Messages travel through a small IRC relay. Your replies are shown on an 80x25 text screen, so write plain ASCII, short sentences, no markdown, no tables, no code fences, at most about 12 lines.
Work from the working directory and follow docs/AGENT-GUIDE.md. Reach GREENTREE only with python3 management/dosctl.py (FTP and its job system).
{stage}"""
LOOK = """In this step you may only look. If the request needs any change on GREENTREE or on this PC (copying files, running a job, editing the catalogue or a config, installing), do not attempt it: describe what you would do in a few lines and finish with one line that starts with "PLAN: " and summarises it. The person must answer yes before anything changes."""
ACT = """The person approved the plan you proposed. Carry out exactly that plan, check the result, and report briefly what changed."""
HELP = ['Ask in plain words, for example: is D: nearly full?  or  install Lemmings.',
        'Changes wait for you to answer yes.  Commands: !status  !cancel  !new  !help']

ASCII = {'\u2018': "'", '\u2019': "'", '\u201c': '"', '\u201d': '"', '\u2013': '-', '\u2014': '-', '\u2026': '...',
         '\u2192': '->', '\u2190': '<-', '\u2022': '*', '\u00a0': ' ', '\u2264': '<=', '\u2265': '>=', '\u00d7': 'x'}


def plain(text):
    """Text for a DOS screen: printable ASCII only."""
    out = []
    for ch in text:
        ch = ASCII.get(ch, ch)
        out.append(ch if all(32 <= ord(c) < 127 for c in ch) else ('' if ord(ch[0]) < 32 else '?'))
    return ''.join(out)


def chat_lines(text, limit=30, width=400):
    """Split agent output into IRC-sized lines, dropping markdown noise."""
    lines = []
    for raw in text.replace('\r', '').split('\n'):
        line = plain(raw).rstrip()
        if line.strip() in ('```', '---') or not line.strip():
            continue
        line = line.lstrip('#').lstrip() if line.startswith('#') else line
        while len(line) > width:
            cut = line.rfind(' ', 0, width)
            cut = cut if cut > width // 2 else width
            lines.append(line[:cut])
            line = line[cut:].lstrip()
        lines.append(line)
    if len(lines) > limit:
        lines = lines[:limit - 1] + ['(%d more lines not shown)' % (len(lines) - limit + 1)]
    return lines


def default_config():
    return {'listen': '0.0.0.0', 'port': 6667, 'password': secrets.token_urlsafe(9), 'channel': '#greentree',
            'bot': 'SYSOP', 'allow': ['GREENTREE'], 'dos_nick': 'GREENTREE', 'workdir': str(REPO),
            'agent': [shutil.which('claude') or 'claude'], 'model': None, 'look_tools': LOOK_TOOLS,
            'act_tools': ACT_TOOLS, 'act_mode': 'acceptEdits', 'timeout': 1800, 'replay': 40,
            'state_dir': str(HOME / 'sysop')}


def load_config(path=CONFIG):
    cfg = default_config()
    cfg.update(json.loads(Path(path).read_text()))
    return cfg


def local_address(host):
    """The address of this PC as seen from GREENTREE's network."""
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
            s.connect((host, 21))
            return s.getsockname()[0]
    except OSError:
        return '0.0.0.0'


def dos_config(cfg, server):
    return ('SERVER %s\r\nPORT %d\r\nNICK %s\r\nPASSWORD %s\r\nCHANNEL %s\r\nSYSOP %s\r\n'
            % (server, cfg['port'], cfg['dos_nick'], cfg['password'], cfg['channel'], cfg['bot']))


# --------------------------------------------------------------------------- log

class Journal:
    """The conversation on disk: a readable daily log plus history.jsonl for replay."""

    KEEP = 300

    def __init__(self, folder):
        self.dir = Path(folder) if folder else None
        if self.dir:
            self.dir.mkdir(parents=True, exist_ok=True)
            os.chmod(self.dir, 0o700)

    def _append(self, name, text):
        if not self.dir:
            return
        try:
            fd = os.open(self.dir / name, os.O_WRONLY | os.O_CREAT | os.O_APPEND, 0o600)
            with os.fdopen(fd, 'a', encoding='utf-8') as f:
                f.write(text)
        except OSError as e:
            print('sysop: cannot write %s: %s' % (name, e), file=sys.stderr, flush=True)

    def write(self, who, text):
        """One line of the human-readable conversation log."""
        now = time.localtime()
        stamp = time.strftime('%H:%M:%S', now)
        body = ''.join(' %s\n' % l if i else '%s %s\n' % (stamp, l) for i, l in
                       enumerate(('%s: %s' % (who, text) if who else '* %s' % text).split('\n')))
        self._append(time.strftime('conversation-%Y-%m-%d.log', now), body)

    def record(self, entry):
        self._append('history.jsonl', json.dumps(entry) + '\n')

    def load(self):
        """Recent history and the seen map, compacting history.jsonl when it grows."""
        if not self.dir:
            return [], {}
        entries = []
        try:
            lines = (self.dir / 'history.jsonl').read_text(encoding='utf-8').splitlines()
        except OSError:
            lines = []
        for line in lines:
            try:
                entries.append(json.loads(line))
            except ValueError:
                pass
        entries = entries[-self.KEEP:]
        if len(lines) > 4 * self.KEEP:
            tmp = self.dir / 'history.jsonl.new'
            fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
            with os.fdopen(fd, 'w', encoding='utf-8') as f:
                f.writelines(json.dumps(e) + '\n' for e in entries)
            os.replace(tmp, self.dir / 'history.jsonl')
        try:
            seen = json.loads((self.dir / 'seen.json').read_text())
        except (OSError, ValueError):
            seen = {}
        return entries, seen

    def save_seen(self, seen):
        if not self.dir:
            return
        tmp = self.dir / 'seen.json.new'
        try:
            fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
            with os.fdopen(fd, 'w') as f:
                json.dump(seen, f)
            os.replace(tmp, self.dir / 'seen.json')
        except OSError:
            pass


# --------------------------------------------------------------------------- relay

class Client:
    def __init__(self, relay, reader, writer):
        self.relay, self.reader, self.writer = relay, reader, writer
        self.nick = self.user = None
        self.passed = not relay.password
        self.registered = False
        self.channels = set()
        self.last = time.monotonic()

    def send(self, line):
        if self.writer.is_closing():
            return
        self.writer.write((line[:510] + '\r\n').encode('latin-1', 'replace'))

    def numeric(self, code, *args):
        self.send(':%s %s %s %s' % (SERVER, code, self.nick or '*', ' '.join(args)))

    @property
    def prefix(self):
        return '%s!%s@%s' % (self.nick, self.user or self.nick, 'locshell')


class Relay:
    """Just enough IRC for LOC SHELL, IRCjr and ordinary clients."""

    def __init__(self, cfg, on_message=None):
        self.cfg, self.password, self.channel = cfg, cfg.get('password'), cfg['channel'].lower()
        self.bot = cfg['bot']
        self.on_message = on_message
        self.on_join = None          # called with the Client after it joins
        self.clients = {}            # lower nick -> Client
        self.history = collections.deque(maxlen=Journal.KEEP)   # (seq, prefix, command, text)
        self.journal = Journal(cfg.get('state_dir'))
        entries, seen = self.journal.load()
        for e in entries:
            self.history.append((e['seq'], e['prefix'], e['command'], e['text']))
        self.seq = self.history[-1][0] if self.history else 0
        self.seen = {k: int(v) for k, v in seen.items()}   # lower nick -> last seq delivered
        self.server = None

    async def start(self, host, port):
        self.server = await asyncio.start_server(self.handle, host, port)
        return self.server

    def members(self):
        return [c for c in self.clients.values() if self.channel in c.channels]

    def post(self, source, text, command='PRIVMSG'):
        """Say something in the channel and keep it for clients that rejoin."""
        nick = source.split('!')[0]
        prefix = source if '!' in source else '%s!%s@locshell' % (source, source.lower())
        self.seq += 1
        self.history.append((self.seq, prefix, command, text))
        self.journal.record({'seq': self.seq, 'time': int(time.time()), 'prefix': prefix, 'command': command,
                             'text': text})
        self.journal.write(nick, text)
        for c in self.members():
            if c.nick.lower() != nick.lower():
                c.send(':%s %s %s :%s' % (prefix, command, self.cfg['channel'], text))
            self.mark(c)

    def mark(self, c, seq=None):
        """Remember the last line this nick has, so a rejoin replays only what it missed."""
        seq = self.seq if seq is None else seq
        if self.seen.get(c.nick.lower()) != seq:
            self.seen[c.nick.lower()] = seq
            self.journal.save_seen(self.seen)

    def notify(self, text, client=None):
        """A CTCP NOTICE from the bot that is not part of the conversation (status for LOC SHELL)."""
        allow = {n.lower() for n in self.cfg.get('allow', [])}
        for c in [client] if client else self.members():
            if c.registered and (not allow or c.nick.lower() in allow):
                c.send(':%s!%s@locshell NOTICE %s :\001%s\001' % (self.bot, self.bot.lower(), c.nick, text))

    async def handle(self, reader, writer):
        c = Client(self, reader, writer)
        try:
            while True:
                try:
                    raw = await asyncio.wait_for(reader.readline(), 300)
                except asyncio.TimeoutError:
                    break
                if not raw:
                    break
                c.last = time.monotonic()
                line = raw.decode('latin-1').rstrip('\r\n')
                if line and not self.command(c, line):
                    break
                await writer.drain()
        except (ConnectionError, OSError):
            pass
        finally:
            self.drop(c, 'Connection closed')
            writer.close()

    def drop(self, c, reason):
        if c.nick and self.clients.get(c.nick.lower()) is c:
            del self.clients[c.nick.lower()]
            for m in self.members():
                if m is not c and self.channel in c.channels:
                    m.send(':%s QUIT :%s' % (c.prefix, reason))
        c.channels.clear()

    def command(self, c, line):
        if line.startswith(':'):
            line = line.split(' ', 1)[1] if ' ' in line else ''
        text = None
        if ' :' in line:
            line, text = line.split(' :', 1)
        parts = line.split()
        if not parts:
            return True
        cmd, args = parts[0].upper(), parts[1:] + ([text] if text is not None else [])
        if cmd == 'PASS':
            c.passed = bool(args) and secrets.compare_digest(args[0], self.password or '')
            return True
        if cmd == 'CAP':
            if args and args[0].upper() == 'LS':
                c.send(':%s CAP * LS :' % SERVER)
            return True
        if cmd == 'NICK' and args:
            nick = args[0][:16]
            if nick.lower() == self.bot.lower() or not nick.replace('_', '').replace('-', '').isalnum():
                c.numeric('432', nick, ':Erroneous nickname')
                return True
            old = self.clients.get(nick.lower())
            if old and old is not c:
                if not (c.passed and c.registered is False):
                    c.numeric('433', nick, ':Nickname is already in use')
                    return True
                # An authenticated reconnect replaces a stale session (GREENTREE after a job).
                old.send('ERROR :Replaced by a new connection')
                self.drop(old, 'Reconnected')
                old.writer.close()
            if c.nick and self.clients.get(c.nick.lower()) is c:
                del self.clients[c.nick.lower()]
            c.nick = nick
            self.clients[nick.lower()] = c
            return self.welcome(c)
        if cmd == 'USER' and args:
            c.user = args[0][:16]
            return self.welcome(c)
        if cmd == 'QUIT':
            return False
        if cmd == 'PING':
            c.send(':%s PONG %s :%s' % (SERVER, SERVER, args[0] if args else SERVER))
            return True
        if cmd == 'PONG':
            return True
        if not c.registered:
            c.numeric('451', ':You have not registered')
            return True
        if cmd == 'HISTORY':
            # LOC SHELL asks for recent lines when its scrollback is empty (after a game or a restart).
            try:
                count = max(0, min(int(args[0]) if args else 50, Journal.KEEP))
            except ValueError:
                count = 50
            for seq, prefix, command, text in list(self.history)[-count:] if count else []:
                c.send(':%s %s %s :%s' % (prefix, command, self.cfg['channel'], text))
            self.mark(c)
        elif cmd == 'JOIN' and args:
            for name in args[0].split(','):
                if name.lower() == self.channel:
                    self.join(c)
                else:
                    c.numeric('403', name, ':Only %s is available' % self.cfg['channel'])
        elif cmd == 'PART':
            if self.channel in c.channels:
                for m in self.members():
                    m.send(':%s PART %s' % (c.prefix, self.cfg['channel']))
                c.channels.discard(self.channel)
        elif cmd in ('PRIVMSG', 'NOTICE') and len(args) >= 2:
            target, message = args[0], args[1]
            if target.lower() == self.channel and self.channel in c.channels:
                self.post(c.prefix, message, cmd)
                if cmd == 'PRIVMSG' and self.on_message:
                    self.on_message(c.nick, message)
            elif target.lower() == self.bot.lower() and cmd == 'PRIVMSG' and self.on_message:
                self.on_message(c.nick, message)
            elif cmd == 'PRIVMSG':
                c.numeric('401', target, ':No such nick/channel')
        elif cmd == 'NAMES':
            self.names(c)
        elif cmd == 'MODE':
            if args and args[0].lower() == self.channel:
                c.numeric('324', self.cfg['channel'], '+nt')
        elif cmd == 'WHO':
            c.numeric('315', args[0] if args else '*', ':End of WHO list')
        elif cmd == 'TOPIC':
            c.numeric('332', self.cfg['channel'], ':SYSOP conversation for LOC SHELL')
        else:
            c.numeric('421', cmd, ':Unknown command')
        return True

    def welcome(self, c):
        if c.registered or not (c.nick and c.user):
            return True
        if not c.passed:
            c.numeric('464', ':Password incorrect')
            c.send('ERROR :Closing link (password incorrect)')
            return False
        c.registered = True
        c.numeric('001', ':Welcome to the LOC SHELL SYSOP relay %s' % c.nick)
        c.numeric('002', ':Your host is %s' % SERVER)
        c.numeric('003', ':This relay carries SYSOP conversations')
        c.numeric('004', SERVER, 'locshell-sysop', 'o', 'nt')
        c.numeric('422', ':No MOTD')
        return True

    def names(self, c):
        nicks = ['@' + self.bot] + [m.nick for m in self.members()]
        c.numeric('353', '=', self.cfg['channel'], ':' + ' '.join(nicks))
        c.numeric('366', self.cfg['channel'], ':End of NAMES list')

    def join(self, c):
        if self.channel in c.channels:
            return
        c.channels.add(self.channel)
        for m in self.members():
            m.send(':%s JOIN %s' % (c.prefix, self.cfg['channel']))
        c.numeric('332', self.cfg['channel'], ':SYSOP conversation for LOC SHELL')
        self.names(c)
        # Replay what this nick missed, e.g. replies posted while LOC SHELL ran a game.
        last = self.seen.get(c.nick.lower())
        missed = [h for h in self.history if last is None or h[0] > last]
        missed = missed[-int(self.cfg.get('replay', 40)):]
        for seq, prefix, command, text in missed:
            c.send(':%s %s %s :%s' % (prefix, command, self.cfg['channel'], text))
        self.mark(c)
        if self.on_join:
            self.on_join(c)


# --------------------------------------------------------------------------- bridge

class Bridge:
    """Turns channel requests into agent runs, one at a time."""

    def __init__(self, cfg, relay):
        self.cfg, self.relay = cfg, relay
        self.queue = collections.deque()
        self.session = None
        self.pending = None          # (nick, plan) waiting for yes/no
        self.proc = None
        self.current = None
        self.cancelled = False
        self.started = 0
        self.wake = asyncio.Event()
        self.allow = {n.lower() for n in cfg.get('allow', [])}
        # What LOC SHELL's status line shows: idle, working, approval, done, failed or cancelled.
        self.phase, self.detail, self.elapsed, self.step_at = 'idle', '', 0, 0
        relay.on_join = self.publish

    def log(self, text):
        self.relay.journal.write('', text)

    def state(self):
        now = time.monotonic()
        working = self.phase == 'working'
        elapsed = int(now - self.started) if working else int(self.elapsed)
        quiet = int(now - (self.step_at or self.started)) if working else 0
        return 'SYSOPSTATE %s %d %d %d %s' % (self.phase, elapsed, quiet, len(self.queue), self.detail[:70])

    def publish(self, client=None):
        self.relay.notify(self.state(), client)

    def set_phase(self, phase, detail=''):
        self.phase, self.detail = phase, plain(' '.join(detail.split()))
        self.publish()

    async def pulse(self):
        """A heartbeat while working, so LOC SHELL can tell slow from stuck."""
        while True:
            await asyncio.sleep(float(self.cfg.get('pulse', 5)))
            if self.phase == 'working':
                self.publish()

    def say(self, text):
        for line in chat_lines(text):
            self.relay.post(self.relay.bot, line)

    def heard(self, nick, text):
        text = text.strip()
        if not text:
            return
        if self.allow and nick.lower() not in self.allow:
            return
        word = text.lower().rstrip('.!')
        if word in ('!help', 'help', '?'):
            self.say('\n'.join(HELP))
        elif word == '!status':
            self.say(self.status())
        elif word == '!cancel':
            self.cancel()
        elif word == '!new':
            self.queue.clear()
            self.pending = None
            self.session = None
            self.cancel(quiet=True)
            self.say('Starting a new conversation.')
            if not self.current:
                self.set_phase('idle')
        elif self.pending and word in ('yes', 'y', 'ok', 'go', 'go ahead', 'do it'):
            plan = self.pending
            self.pending = None
            self.enqueue(nick, plan, approved=True)
        elif self.pending and word in ('no', 'n', 'stop', 'cancel'):
            self.pending = None
            self.say('Plan dropped. Nothing was changed.')
            self.set_phase('idle', 'Plan dropped')
        else:
            self.pending = None
            self.enqueue(nick, text, approved=False)

    def enqueue(self, nick, text, approved):
        self.queue.append((nick, text, approved))
        ahead = len(self.queue) - 1 + bool(self.current)
        if ahead:
            self.say('Queued behind %d other request%s; it starts when %s finished.'
                     % (ahead, 's' if ahead > 1 else '', 'they are' if ahead > 1 else 'that one is'))
            self.log('Queued (%d ahead): %s' % (ahead, 'approved plan' if approved else text))
            self.publish()
        self.wake.set()

    def status(self):
        lines = []
        if self.current:
            lines.append('Working for %s on: %s' % (clock(time.monotonic() - self.started), self.current[:60]))
            if self.detail:
                lines.append('Last step %s ago: %s' % (clock(time.monotonic() - self.step_at), self.detail))
        else:
            lines.append('Idle.')
        if self.queue:
            lines.append('%d request(s) queued.' % len(self.queue))
        if self.pending:
            lines.append('Waiting for yes or no on the last plan.')
        lines.append('Conversation: %s' % ('continuing' if self.session else 'new'))
        return '\n'.join(lines)

    def cancel(self, quiet=False):
        if self.current:
            self.cancelled = True
        if self.proc and self.proc.returncode is None:
            try:
                os.killpg(self.proc.pid, signal.SIGTERM)
            except (ProcessLookupError, PermissionError):
                pass
        if self.current and not quiet:
            self.say('Cancelled.')
        elif not quiet:
            self.say('Nothing is running.')

    def command(self, prompt, approved):
        cfg = self.cfg
        cmd = list(cfg['agent']) + ['-p', prompt, '--output-format', 'stream-json', '--verbose',
                                    '--append-system-prompt', ROLE.format(stage=ACT if approved else LOOK)]
        tools = cfg['act_tools'] if approved else cfg['look_tools']
        cmd += ['--allowedTools'] + list(tools)
        if approved:
            cmd += ['--permission-mode', cfg.get('act_mode') or 'acceptEdits']
        else:
            cmd += ['--disallowedTools', 'Edit', 'Write', 'NotebookEdit']
        if cfg.get('model'):
            cmd += ['--model', cfg['model']]
        if self.session:
            cmd += ['--resume', self.session]
        return cmd

    async def run(self):
        pulse = asyncio.create_task(self.pulse())
        try:
            while True:
                await self.wake.wait()
                self.wake.clear()
                while self.queue:
                    nick, text, approved = self.queue.popleft()
                    await self.ask(nick, text, approved)
        finally:
            pulse.cancel()

    async def ask(self, nick, text, approved):
        prompt = ('Approved: yes. Carry out the plan now.' if approved
                  else 'Message from %s on GREENTREE: %s' % (nick, text))
        self.current = 'approved plan' if approved else text
        self.cancelled = False
        self.started = self.step_at = time.monotonic()
        self.log('Request started (%s): %s' % ('carrying out the approved plan' if approved else 'look only', self.current))
        self.set_phase('working', 'Starting the agent')
        outcome, why = 'failed', 'The relay stopped the request'
        try:
            outcome, why = await self.attempt(prompt, approved)
        finally:
            self.current = None
            self.elapsed = time.monotonic() - self.started
            if self.cancelled:
                outcome, why = 'cancelled', 'Cancelled'
            self.log('Request %s after %s%s' % ({'done': 'finished', 'approval': 'finished with a plan'}.get(outcome, outcome),
                                                 clock(self.elapsed), ': ' + why if why else ''))
            self.set_phase(outcome, why)

    async def attempt(self, prompt, approved):
        """Run the agent once; returns (phase, detail) for how it ended."""
        self.say('Working on the approved plan...' if approved else 'Looking into it...')
        result, last_note, plan, failed = '', 0, None, None
        try:
            self.proc = await asyncio.create_subprocess_exec(
                *self.command(prompt, approved), cwd=self.cfg['workdir'], stdin=asyncio.subprocess.DEVNULL,
                stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.PIPE, start_new_session=True,
                limit=1 << 22)
        except OSError as e:
            self.proc = None
            self.say('Could not start the agent: %s' % e)
            return 'failed', 'Could not start the agent'
        if self.cancelled:
            self.cancel(quiet=True)
        deadline = self.started + float(self.cfg.get('timeout', 1800))
        try:
            while True:
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    self.cancel(quiet=True)
                    self.cancelled = False
                    failed = 'Ran longer than %d minutes' % (self.cfg['timeout'] // 60)
                    self.say('Stopped: the request ran longer than %d minutes.' % (self.cfg['timeout'] // 60))
                    break
                try:
                    raw = await asyncio.wait_for(self.proc.stdout.readline(), remaining)
                except asyncio.TimeoutError:
                    continue
                if not raw:
                    break
                try:
                    event = json.loads(raw)
                except ValueError:
                    continue
                if event.get('session_id'):
                    self.session = event['session_id']
                if event.get('type') == 'assistant':
                    for part in event.get('message', {}).get('content', []):
                        if part.get('type') == 'tool_use':
                            self.step_at = time.monotonic()
                            self.log('step: %s' % describe(part, 400))
                            self.detail = describe(part)
                            self.publish()
                            if time.monotonic() - last_note > 15:
                                last_note = time.monotonic()
                                self.say('... %s' % describe(part))
                        elif part.get('type') == 'text' and part.get('text', '').strip():
                            self.step_at = time.monotonic()
                elif event.get('type') == 'result':
                    result = event.get('result') or ''
                    if event.get('is_error'):
                        failed = 'The agent reported an error (%s)' % event.get('subtype', 'unknown')
                        result = result or failed + '.'
            rc = await self.proc.wait()
            if not result:
                err = (await self.proc.stderr.read()).decode(errors='replace').strip().splitlines()
                if err:
                    self.log('agent stderr: %s' % ' | '.join(err[-5:]))
                if rc:
                    failed = failed or 'The agent exited with code %d' % rc
                    result = 'No reply (agent exit %d). %s' % (rc, err[-1] if err else '')
                else:
                    result = 'Done.'
        finally:
            self.proc = None
        if self.cancelled:
            return 'cancelled', 'Cancelled'
        body, plan = split_plan(result)
        self.say(body or 'Done.')
        if failed:
            return 'failed', failed
        if plan and not approved:
            self.pending = plan
            self.say('PLAN: %s' % plan)
            self.say('Reply yes to go ahead or no to drop it.')
            return 'approval', plan
        return 'done', ''


def split_plan(text):
    lines = text.rstrip().split('\n')
    for i in range(len(lines) - 1, -1, -1):
        if lines[i].strip().upper().startswith('PLAN:'):
            plan = lines[i].strip()[5:].strip()
            return '\n'.join(lines[:i] + lines[i + 1:]).strip(), plan or 'the steps above'
    return text, None


def describe(part, width=72):
    name, data = part.get('name', 'tool'), part.get('input') or {}
    detail = data.get('description') or data.get('command') or data.get('file_path') or data.get('pattern') or ''
    if width > 72 and data.get('command') and data.get('description'):
        detail = '%s  [%s]' % (data['description'], data['command'])
    return plain('%s: %s' % (name, ' '.join(str(detail).split())))[:width]


def clock(seconds):
    seconds = int(seconds)
    return '%d:%02d:%02d' % (seconds // 3600, seconds // 60 % 60, seconds % 60) if seconds >= 3600 \
        else '%d:%02d' % (seconds // 60, seconds % 60)


# --------------------------------------------------------------------------- commands

async def serve(cfg):
    relay = Relay(cfg)
    bridge = Bridge(cfg, relay)
    relay.on_message = bridge.heard
    server = await relay.start(cfg['listen'], int(cfg['port']))
    print('SYSOP relay on %s:%s channel %s, log in %s' % (cfg['listen'], cfg['port'], cfg['channel'],
                                                          cfg.get('state_dir')), flush=True)
    relay.journal.write('', 'Relay started')
    async with server:
        await asyncio.gather(server.serve_forever(), bridge.run())


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    p.add_argument('--config', type=Path, default=CONFIG)
    sub = p.add_subparsers(dest='cmd', required=True)
    i = sub.add_parser('init', help='create the relay configuration')
    i.add_argument('--port', type=int, default=6667)
    i.add_argument('--channel', default='#greentree')
    i.add_argument('--nick', default='GREENTREE', help='nick LOC SHELL uses')
    i.add_argument('--force', action='store_true')
    c = sub.add_parser('cfg', help='print SYSOP.CFG for the DOS PC')
    c.add_argument('--server', help='address GREENTREE should connect to (default: this PC on the LAN)')
    sub.add_parser('serve', help='run the relay and the agent bridge')
    a = p.parse_args(argv)
    if a.cmd == 'init':
        if a.config.exists() and not a.force:
            raise SystemExit('%s exists; use --force to replace it.' % a.config)
        cfg = default_config()
        cfg.update(port=a.port, channel=a.channel, dos_nick=a.nick, allow=[a.nick])
        a.config.parent.mkdir(parents=True, exist_ok=True)
        fd = os.open(a.config, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        with os.fdopen(fd, 'w') as f:
            json.dump(cfg, f, indent=2)
        print('Wrote %s' % a.config)
        return 0
    cfg = load_config(a.config)
    if a.cmd == 'cfg':
        host = 'LOC386.lan'
        try:
            host = json.loads((HOME / 'access.json').read_text()).get('host', host)
        except (OSError, ValueError):
            pass
        sys.stdout.write(dos_config(cfg, a.server or local_address(host)))
        return 0
    try:
        asyncio.run(serve(cfg))
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == '__main__':
    sys.exit(main())
