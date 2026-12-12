import io
from pathlib import Path
import sys
import unittest
import wave

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
from receive_wav import extract_wav


class MultipartContract(unittest.TestCase):
    def setUp(self):
        output = io.BytesIO()
        with wave.open(output, "wb") as audio:
            audio.setparams((1, 2, 16000, 0, "NONE", "not compressed"))
            audio.writeframes(b"\0\0" * 80000)
        self.wav = output.getvalue()
        self.content_type = "multipart/form-data; boundary=ttgo-test"
        self.body = (b'--ttgo-test\r\nContent-Disposition: form-data; name="file"; '
                     b'filename="recording.wav"\r\nContent-Type: audio/wav\r\n\r\n' +
                     self.wav + b"\r\n--ttgo-test--\r\n")

    def test_roundtrip(self):
        data, pcm = extract_wav(self.content_type, self.body)
        self.assertEqual(data, self.wav)
        self.assertEqual(len(pcm), 160000)

    def test_wrong_form_field(self):
        with self.assertRaises(ValueError):
            extract_wav(self.content_type, self.body.replace(b'name="file"', b'name="audio"'))

    def test_truncated_multipart(self):
        with self.assertRaises(ValueError):
            extract_wav(self.content_type, self.body[:-20])

    def test_wrong_sample_rate(self):
        wrong = self.body.replace((16000).to_bytes(4, "little"), (8000).to_bytes(4, "little"), 1)
        with self.assertRaises(ValueError):
            extract_wav(self.content_type, wrong)


if __name__ == "__main__":
    unittest.main()
