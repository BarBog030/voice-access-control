# Speaker embedding checkpoint

[Application README](../README.md) · [Project overview](../../README.md)

`logmel-80000-lstm-stat-pool.pt` is the bundled default model, trained by Bartlomiej Bogusz from random initialization.

| Property | Value |
| --- | --- |
| Input | 16 kHz mono speech, 40 normalized log-mel bands |
| Encoder | Two-layer Bi-LSTM, 128 hidden units per direction, attention/statistical pooling |
| Output | 256-D speaker embedding |
| Serving | 300-frame windows, step 120; mean recording embedding |
| Size | 3,531,820 bytes |
| License | [MIT](../../LICENSE), copyright 2025-2026 Bartlomiej Bogusz |
| SHA-256 | `9debc09c606e5a3c7fbc1cab91f8867cd6158a1800d06c21df5a47122e365b55` |

The thesis uses LibriSpeech and MUSAN; [dataset attribution](../../README.md#license-and-credits) is separate from the license for these weights. Reported thesis EER values are historical; no exact mapping from this checkpoint to a reported benchmark is claimed. Silero VAD is downloaded separately on first use. No dataset recordings are included.
