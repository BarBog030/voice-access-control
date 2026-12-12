# Speaker Embedding Experiments

**Completed master's thesis research: two model families, three acoustic representations, 256-dimensional speaker embeddings.**

PyTorch · librosa · Silero VAD · LibriSpeech · MUSAN

[Project overview](../README.md) · [speaker-auth README](../speaker-auth/README.md) · [Results](#results-and-operating-points) · [Architecture and figures](docs/ARCHITECTURE.md)

I implemented and compared Bi-LSTM and ECAPA-TDNN-inspired encoders trained with online cosine triplet loss. The experiments informed the choice of a compact Bi-LSTM for the [speaker-auth application](../speaker-auth/README.md). Inference runs on the server; the [ESP-IDF client](../ttgo-speaker/README.md) captures audio and displays the result.

This folder preserves the completed research. Results below come from the original thesis and defense presentation.

## Results and operating points

| Acoustic input | ECAPA-TDNN-inspired EER ↓ | Bi-LSTM EER ↓ |
| --- | ---: | ---: |
| **40 log-mel bands** | **1.95%** | **2.61%** |
| 40 MFCC coefficients | 2.44% | 2.96% |
| 40 MFCC + delta + delta-delta | 2.20% | 3.02% |

Log-mel features performed best for both model families. The thesis reports approximate model sizes of **3.5 MB for Bi-LSTM** and **28 MB for the convolutional model**; the compact Bi-LSTM remains the bundled serving default. The API also supports a [locally supplied ECAPA checkpoint](../speaker-auth/README.md#use-a-locally-supplied-ecapa-checkpoint). This is a storage comparison, not a latency or on-device inference benchmark.

<table>
  <tr><th>Convolutional model · 40 log-mel</th><th>Bi-LSTM · 40 log-mel</th></tr>
  <tr>
    <td><a href="docs/images/det-ecapa-logmel.png"><img src="docs/images/det-ecapa-logmel.png" width="460" alt="Original thesis DET curve: convolutional log-mel model, EER 1.95 percent"/></a></td>
    <td><a href="docs/images/det-bilstm-logmel.png"><img src="docs/images/det-bilstm-logmel.png" width="460" alt="Original thesis DET curve: Bi-LSTM log-mel model, EER 2.61 percent"/></a></td>
  </tr>
</table>

*Original DET plots from thesis Table 3, p. 43. EER is the pairwise operating point where false acceptance and false rejection are equal; it is not identification accuracy. The application's default 0.54 acceptance threshold is a separate, configurable operating point. [Additional DET curves](docs/ARCHITECTURE.md#additional-det-curves).*

## Research pipeline

```mermaid
flowchart TB
    Audio["LibriSpeech recordings · 16 kHz mono"] --> Features["Silero VAD · log-mel or MFCC<br/>Per-utterance normalization"]
    Augment["Training augmentation helpers<br/>Time stretching · MUSAN noise · SpecAugment"] -.-> Features
    Features --> Cache[("Feature cache")]
    Cache --> Batch["10 speakers × 8 utterances<br/>350-frame random crops"]
    Batch --> Models["Bi-LSTM or convolutional encoder<br/>256-D normalized embeddings"]
    Models --> Loss["Online cosine triplet loss<br/>Adam optimization"]
    Loss --> Evaluate["Same / different speaker pairs<br/>Cosine scores · EER · DET curves"]
```

The diagram summarizes the experiment design. The preserved preprocessing entry point prepares **clean features only**; augmentation helpers remain available in the source. Corpus downloads, combined-split preparation, and feature caches are not bundled.

| Split reported in the thesis | LibriSpeech subsets | Speakers | Recordings |
| --- | --- | ---: | ---: |
| Training | train-clean-100 + train-clean-360 | 1,172 | 132,553 |
| Development | dev-clean + dev-other | 73 | 5,567 |
| Test | test-clean + test-other | 73 | 5,559 |

*Historical counts before filtering/augmentation; not recomputed from bundled data.*

## Model architectures

- **Bi-LSTM:** two bidirectional layers, 128 hidden units per direction, learned attention, weighted mean/std pooling, projection and L2 normalization.
- **ECAPA-TDNN-inspired:** 1-D convolutions, four SE residual blocks, attentive statistics pooling, projection and L2 normalization. The thesis uses the shorter label “ECAPA-TDNN”; this implementation does not include canonical Res2Net blocks or multi-layer feature aggregation.

[Layer diagrams and dimensions](docs/ARCHITECTURE.md#model-architectures). The configured attention/pooling variants output 256-D embeddings.

## Training objective

For anchor `a`, same-speaker positive `p`, and different-speaker negative `n`, training averages the active losses:

$$
L = \operatorname{mean}_{\text{active triplets}}\max(0,\;s(a,n)-s(a,p)+0.3)
$$

Here `s` is cosine similarity. Batches contain 10 speakers × 8 utterances. The thesis comparison reports 50,000 training steps per variant, development evaluation every 1,000 steps using 5,000 triplets, and final evaluation with 10,000 triplets. The retained configuration represents an individual experiment, not every reported run.

## Code map

| Files | Role |
| --- | --- |
| [config.py](config.py), [create_csv.py](create_csv.py), [preprocess_to_mfcc.py](preprocess_to_mfcc.py) | Experiment settings, corpus manifests, clean feature caches |
| [voice_features.py](voice_features.py), [data_aug.py](data_aug.py), [vad_cleaner.py](vad_cleaner.py) | Acoustic features, augmentation helpers, speech detection |
| [lstm.py](lstm.py), [ecapa_tdnn.py](ecapa_tdnn.py), [model_factory.py](model_factory.py) | Encoders and architecture selection |
| [train_nn_online.py](train_nn_online.py) | Speaker-balanced batches, triplet loss, checkpoints, development evaluation |
| [model_evaluation.py](model_evaluation.py), [model_evaluation_gpu_batch.py](model_evaluation_gpu_batch.py) | Historical sliding-window and batched evaluation protocols |
| [Notebooks/](Notebooks/), [archive/](archive/) | Historical plot exploration and tests targeting an earlier API |

## Project status

Completed thesis experiments; training and evaluation are retained for reference and have not been rerun. The [serving checkpoint](../speaker-auth/pretrained-models/README.md) is included under MIT. Datasets, feature caches, raw logs, and the other checkpoints are not bundled. To try the system, follow the [application setup](../speaker-auth/README.md#local-setup).

[MIT license](../LICENSE) · [Dataset and dependency attribution](../README.md#license-and-credits).
