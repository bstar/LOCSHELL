import asyncio, json, sys, tempfile, textwrap, unittest
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'management'))
import sysop

FAKE = textwrap.dedent('''
    import json, sys, time
    args = sys.argv[1:]
    prompt = args[args.index('-p') + 1]
    with open(sys.argv[0] + '.log', 'a') as f:
        f.write(json.dumps(args) + '\\n')
    out = lambda e: print(json.dumps(e), flush=True)
    out({'type': 'system', 'subtype': 'init', 'session_id': 'S1'})
    out({'type': 'assistant', 'message': {'content': [{'type': 'tool_use', 'name': 'Bash',
         'input': {'description': 'Check D: free space'}}]}})
    if 'slow' in prompt:
        time.sleep(30)
    if 'install' in prompt:
        text = 'D: has room.\\n\\u201cLemmings\\u201d fits \\u2014 22 MB.\\nPLAN: copy Lemmings to D:\\\\GAMES'
    elif 'Approved' in prompt:
        text = 'Installed Lemmings.'
    else:
        text = 'D: has 36 MB free.'
    out({'type': 'result', 'subtype': 'success', 'is_error': False, 'result': text, 'session_id': 'S1'})
''')


class Irc:
    def __init__(self, reader, writer):
        self.r, self.w = reader, writer

    @classmethod
    async def open(cls, port, nick, password):
        r, w = await asyncio.open_connection('127.0.0.1', port)
        c = cls(r, w)
        c.send('PASS %s' % password)
        c.send('NICK %s' % nick)
        c.send('USER %s 0 * :LOC SHELL' % nick.lower())
        return c

    def send(self, line):
        self.w.write((line + '\r\n').encode())

    async def until(self, text, timeout=10):
        seen = []
        while True:
            line = (await asyncio.wait_for(self.r.readline(), timeout)).decode().rstrip()
            if not line:
                raise AssertionError('closed; saw %r' % seen)
            seen.append(line)
            if text in line:
                return seen

    def close(self):
        self.w.close()


class SysopTests(unittest.IsolatedAsyncioTestCase):
    async def asyncSetUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        fake = Path(self.tmp.name) / 'agent.py'
        fake.write_text(FAKE)
        self.log = Path(str(fake) + '.log')
        self.cfg = sysop.default_config()
        self.cfg.update(password='secret', agent=[sys.executable, str(fake)], workdir=self.tmp.name, timeout=20)
        self.relay = sysop.Relay(self.cfg)
        self.bridge = sysop.Bridge(self.cfg, self.relay)
        self.relay.on_message = self.bridge.heard
        self.server = await self.relay.start('127.0.0.1', 0)
        self.port = self.server.sockets[0].getsockname()[1]
        self.task = asyncio.create_task(self.bridge.run())

    async def asyncTearDown(self):
        self.bridge.cancel(quiet=True)
        self.task.cancel()
        self.server.close()
        await self.server.wait_closed()
        self.tmp.cleanup()

    async def joined(self, nick='GREENTREE', password='secret'):
        c = await Irc.open(self.port, nick, password)
        await c.until(' 001 ')
        c.send('JOIN #greentree')
        await c.until(' 366 ')
        return c

    async def test_wrong_password_is_refused(self):
        c = await Irc.open(self.port, 'GREENTREE', 'nope')
        seen = await c.until('ERROR')
        self.assertTrue(any(' 464 ' in l for l in seen))
        c.close()

    async def test_question_gets_answer_and_progress(self):
        c = await self.joined()
        c.send('PRIVMSG #greentree :how full is D:?')
        seen = await c.until('D: has 36 MB free.')
        self.assertTrue(any('Looking into it' in l for l in seen))
        self.assertTrue(any(':SYSOP!' in l and 'Bash: Check D: free space' in l for l in seen))
        args = json.loads(self.log.read_text().splitlines()[0])
        self.assertIn('--disallowedTools', args)
        self.assertNotIn('--resume', args)
        self.assertNotIn('Bash', args[args.index('--allowedTools') + 1:args.index('--disallowedTools')])
        c.close()

    async def test_change_waits_for_yes_then_resumes_with_write_tools(self):
        c = await self.joined()
        c.send('PRIVMSG #greentree :install lemmings')
        seen = await c.until('Reply yes')
        text = '\n'.join(seen)
        self.assertIn('"Lemmings" fits - 22 MB.', text)
        self.assertIn('PLAN: copy Lemmings to D:\\GAMES', text)
        self.assertEqual(len(self.log.read_text().splitlines()), 1)
        c.send('PRIVMSG #greentree :yes')
        await c.until('Installed Lemmings.')
        args = json.loads(self.log.read_text().splitlines()[1])
        self.assertEqual(args[args.index('--resume') + 1], 'S1')
        self.assertIn('acceptEdits', args)
        self.assertIn('Bash', args)
        c.close()

    async def test_no_drops_the_plan(self):
        c = await self.joined()
        c.send('PRIVMSG #greentree :install lemmings')
        await c.until('Reply yes')
        c.send('PRIVMSG #greentree :no')
        await c.until('Plan dropped')
        self.assertEqual(len(self.log.read_text().splitlines()), 1)
        c.close()

    async def test_replays_replies_missed_while_away(self):
        c = await self.joined()
        c.send('PRIVMSG #greentree :how full is D:?')
        await c.until('Looking into it')
        c.send('QUIT :running a game')
        c.close()
        await asyncio.sleep(1.5)   # the answer arrives while GREENTREE is away
        c = await self.joined()
        await c.until('D: has 36 MB free.')
        c.close()

    async def test_reconnect_replaces_stale_session(self):
        old = await self.joined()
        new = await self.joined()
        await old.until('ERROR')
        old.close()
        new.send('PRIVMSG #greentree :!status')
        await new.until('Idle.')
        new.close()

    async def test_cancel_and_status(self):
        c = await self.joined()
        c.send('PRIVMSG #greentree :slow question')
        await c.until('Looking into it')
        c.send('PRIVMSG #greentree :!status')
        await c.until('Working for')
        c.send('PRIVMSG #greentree :!cancel')
        await c.until('Cancelled.')
        c.close()

    async def test_other_nicks_are_not_obeyed(self):
        c = await self.joined('VISITOR')
        c.send('PRIVMSG #greentree :install lemmings')
        c.send('PING :x')
        await c.until('PONG')
        await asyncio.sleep(0.5)
        self.assertFalse(self.log.exists())
        c.close()


class TextTests(unittest.TestCase):
    def test_chat_lines_are_plain_ascii(self):
        lines = sysop.chat_lines('## Title\n```\n\u201cHi\u201d \u2192 there\n\n' + 'x ' * 300)
        self.assertEqual(lines[0], 'Title')
        self.assertEqual(lines[1], '"Hi" -> there')
        self.assertTrue(all(len(l) <= 400 and l.isascii() for l in lines))

    def test_dos_config(self):
        cfg = sysop.default_config()
        cfg.update(password='pw')
        text = sysop.dos_config(cfg, '192.168.86.57')
        self.assertIn('SERVER 192.168.86.57\r\n', text)
        self.assertIn('PASSWORD pw\r\n', text)


if __name__ == '__main__':
    unittest.main()
