# Display states

[Firmware overview](../README.md) · [UI architecture](ARCHITECTURE.md#api-and-lcd)

Previews use the same renderer as the LCD, enlarged from **240 × 135** without
smoothing. Signal levels, username and scores are illustrative.
Click any image for the full-size preview.

## Main flow

<table>
  <tr><th>Ready</th><th>Recording</th></tr>
  <tr>
    <td><a href="images/ui/ready.png"><img src="images/ui/ready.png" width="360" alt="Ready to start a new voice recording"/></a></td>
    <td><a href="images/ui/recording.png"><img src="images/ui/recording.png" width="360" alt="Recording with amplitude bars, progress and elapsed duration"/></a></td>
  </tr>
  <tr><th>Uploading WAV</th><th>Waiting for the server</th></tr>
  <tr>
    <td><a href="images/ui/uploading.png"><img src="images/ui/uploading.png" width="360" alt="WAV payload upload progress"/></a></td>
    <td><a href="images/ui/verifying.png"><img src="images/ui/verifying.png" width="360" alt="Animated waiting screen after the WAV has been sent"/></a></td>
  </tr>
  <tr><th>Recognized speaker</th><th>No speaker match</th></tr>
  <tr>
    <td><a href="images/ui/accepted.png"><img src="images/ui/accepted.png" width="360" alt="Accepted result with example user BARBOG and SCORE 0.7328"/></a></td>
    <td><a href="images/ui/rejected.png"><img src="images/ui/rejected.png" width="360" alt="Valid negative match with example SCORE 0.4317"/></a></td>
  </tr>
  <tr><th>More speech needed</th><th>Server error</th></tr>
  <tr>
    <td><a href="images/ui/speech-required.png"><img src="images/ui/speech-required.png" width="360" alt="Not enough speech after VAD; retry guidance without a score"/></a></td>
    <td><a href="images/ui/error.png"><img src="images/ui/error.png" width="360" alt="Red request error with example server HTTP status 503"/></a></td>
  </tr>
</table>

SCORE is the best cosine similarity, not a confidence percentage. The server
decides acceptance. Too little speech after VAD produces a retry hint without
SCORE because inference did not run; a server/network failure remains an error.
Results stay visible for four seconds by default.

<details>
<summary>Startup, storage and connection states</summary>

<table>
  <tr><th>Starting</th><th>Preparing storage</th></tr>
  <tr>
    <td><a href="images/ui/starting.png"><img src="images/ui/starting.png" width="360" alt="Device initialization"/></a></td>
    <td><a href="images/ui/preparing.png"><img src="images/ui/preparing.png" width="360" alt="Preparing the audio file before capture"/></a></td>
  </tr>
  <tr><th>Finalizing WAV</th><th>Waiting for network</th></tr>
  <tr>
    <td><a href="images/ui/saving.png"><img src="images/ui/saving.png" width="360" alt="Finalizing and publishing the completed WAV"/></a></td>
    <td><a href="images/ui/connecting.png"><img src="images/ui/connecting.png" width="360" alt="Waiting for network readiness before upload"/></a></td>
  </tr>
  <tr><th colspan="2">Saved locally — API URL not configured</th></tr>
  <tr>
    <td colspan="2" align="center"><a href="images/ui/local.png"><img src="images/ui/local.png" width="360" alt="Audio saved on the device without uploading"/></a></td>
  </tr>
</table>

</details>

Previews are exported by [display_scene_tests](../tests/host/display_scene_test.c)
from [display_scene.c](../components/display/display_scene.c), then converted
to PNG at 3× nearest-neighbour scale.
