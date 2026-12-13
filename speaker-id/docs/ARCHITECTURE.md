# Model architectures and result figures

[Research overview and results](../README.md)

## Model architectures

### Bi-LSTM

Two bidirectional layers, attention-weighted mean/std pooling, and a 256-D projection. Shapes use batch size `B`, frame count `T`, and feature count `F`.

```mermaid
%%{init: {"flowchart": {"nodeSpacing": 24, "rankSpacing": 28, "padding": 10, "wrappingWidth": 340, "subGraphTitleMargin": {"top": 8, "bottom": 12}}}}%%
flowchart TB
    Input["Acoustic features<br/>B × T × F"] --> LSTM["2-layer Bi-LSTM<br/>128 hidden units per direction"]
    LSTM --> Frames["Frame representations<br/>B × T × 256"]
    Frames --> Attention["Linear → tanh → softmax over time<br/>Learned frame weights"]
    Frames --> Pool["Weighted mean + standard deviation<br/>Concatenate → B × 512"]
    Attention --> Pool
    Pool --> Projection["Linear: 512 → 256<br/>Batch normalization"]
    Projection --> Embedding["L2 normalization<br/>B × 256 speaker embeddings"]
    classDef model fill:#ecfdf5,stroke:#059669,color:#064e3b
    class Input,LSTM,Frames,Attention,Pool,Projection,Embedding model
```

### ECAPA-TDNN-inspired encoder

SE residual blocks and attentive statistical pooling; the implementation omits canonical Res2Net blocks and multi-layer feature aggregation.

```mermaid
%%{init: {"flowchart": {"nodeSpacing": 24, "rankSpacing": 28, "padding": 10, "wrappingWidth": 340, "subGraphTitleMargin": {"top": 8, "bottom": 12}}}}%%
flowchart TB
    Input["Acoustic features<br/>B × T × F"] --> Transpose["Transpose → B × F × T"]
    Transpose --> Stem["Conv1D + BatchNorm + ReLU<br/>512 channels · kernel 5"]
    Stem --> Blocks["4 squeeze-and-excitation residual blocks<br/>Kernel / dilation: 3/2, 3/3, 3/4, 1/1"]
    Blocks --> Mix["Conv1D + BatchNorm + ReLU<br/>512 channels · kernel 1"]
    Mix --> Pool["Attentive statistical pooling<br/>Weighted mean + std → B × 1024"]
    Pool --> Project["BatchNorm → Linear 1024 → 256<br/>BatchNorm → L2 normalization"]
    Project --> Embedding["B × 256 speaker embeddings"]
    classDef model fill:#eff6ff,stroke:#2563eb,color:#172554
    class Input,Transpose,Stem,Blocks,Mix,Pool,Project,Embedding model
```

## Additional DET curves

<table>
  <tr><th>Convolutional · MFCC 40</th><th>Bi-LSTM · MFCC 40</th></tr>
  <tr>
    <td><a href="images/det-ecapa-mfcc40.png"><img src="images/det-ecapa-mfcc40.png" width="460" alt="Original convolutional MFCC-40 DET curve"/></a></td>
    <td><a href="images/det-bilstm-mfcc40.png"><img src="images/det-bilstm-mfcc40.png" width="460" alt="Original Bi-LSTM MFCC-40 DET curve"/></a></td>
  </tr>
  <tr><th>Convolutional · MFCC 120</th><th>Bi-LSTM · MFCC 120</th></tr>
  <tr>
    <td><a href="images/det-ecapa-mfcc120.png"><img src="images/det-ecapa-mfcc120.png" width="460" alt="Original convolutional MFCC-120 DET curve"/></a></td>
    <td><a href="images/det-bilstm-mfcc120.png"><img src="images/det-bilstm-mfcc120.png" width="460" alt="Original Bi-LSTM MFCC-120 DET curve"/></a></td>
  </tr>
</table>

*DET plots from the original experiments. Log-mel curves and the six EER results are in the [research README](../README.md#results-and-operating-points).*

## Experiment settings

The original model comparison uses 350-frame crops, 256-D embeddings, 10 speakers × 8 utterances per batch, and cosine triplet loss with margin 0.3. Current source defaults describe an individual experiment; corpus data, caches, raw logs, and per-experiment checkpoints are not bundled. The preparation entry point produces clean features; augmentation helpers remain in the source.

The sliding-window evaluator averages window embeddings; the batched evaluator trims sampled utterances to a shared length. Both preserve the historical EER search over thresholds from 0 to 1. Trial sampling is random. The application uses separate 300-frame serving windows and a configurable acceptance threshold, defaulting to 0.54. See the [serving pipeline](../../speaker-auth/docs/ARCHITECTURE.md#audio-pipeline) and [API configuration](../../speaker-auth/README.md#configuration).
