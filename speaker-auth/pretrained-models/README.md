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

The model experiments use LibriSpeech and MUSAN; [dataset attribution](../../README.md#license-and-credits) is separate from the license for these weights. Reported EER values come from earlier experiments; no exact mapping from this checkpoint to a reported benchmark is claimed. Silero VAD is downloaded separately on first use. No dataset recordings are included.

## Optional local ECAPA checkpoint

For `logmel-30000-ecapa-tdnn.pt`, set `MODEL_ARCHITECTURE=ecapa_tdnn` and
`MODEL_PATH` to the supplied file. The supported implementation matches
[speaker-id/ecapa_tdnn.py](../../speaker-id/ecapa_tdnn.py): 512 channels,
four SE residual blocks, attentive statistics pooling, a 256-D projection
and L2 normalization. This is the project's ECAPA-inspired encoder, not
an interchangeable checkpoint from an arbitrary ECAPA library.

The supplied file was checked by strict state-dictionary loading and finite
256-D inference, including the shared enrollment/identification paths on
a microphone WAV. This validates integration, not recognition accuracy.
Keep old voiceprints with their original checkpoint and enroll users again
in a separate database. See [configuration and startup](../README.md#use-a-locally-supplied-ecapa-checkpoint).
