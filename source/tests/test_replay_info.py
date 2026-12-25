import importlib.util
import io
import pathlib
import struct
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('replay_info', pathlib.Path(__file__).parents[1] / 'tools/replay_info.py')
replay_info = importlib.util.module_from_spec(spec)
spec.loader.exec_module(replay_info)


class ReplayInfoTests(unittest.TestCase):
    def inspect(self, data):
        with tempfile.NamedTemporaryFile() as recording:
            recording.write(data)
            recording.flush()
            output = io.StringIO()
            with patch.object(sys, 'argv', ['replay_info.py', recording.name]), redirect_stdout(output):
                result = replay_info.main()
            return result, output.getvalue()

    def test_short_file_header_reports_error_without_traceback(self):
        result, output = self.inspect(b'MCREC001')
        self.assertEqual(result, 1)
        self.assertIn('truncated file header', output.lower())

    def test_short_record_header_reports_incomplete_tail(self):
        result, output = self.inspect(replay_info.HEADER.pack(b'MCREC001', 4, 0, 0, b'') + b'\x01')
        self.assertEqual(result, 1)
        self.assertIn('truncated record header', output.lower())
        self.assertIn('0 packets over 0.0s', output)

    def test_short_payload_excludes_unplayable_delta(self):
        result, output = self.inspect(replay_info.HEADER.pack(b'MCREC001', 4, 0, 0, b'') + struct.pack('<II', 100, 9000) + b'partial')
        self.assertEqual(result, 1)
        self.assertIn('truncated record payload', output.lower())
        self.assertIn('0 packets over 0.0s', output)

    def test_clean_eof_succeeds(self):
        result, output = self.inspect(replay_info.HEADER.pack(b'MCREC001', 4, 0, 0, b''))
        self.assertEqual(result, 0)
        self.assertNotIn('truncated', output)


if __name__ == '__main__':
    unittest.main()
