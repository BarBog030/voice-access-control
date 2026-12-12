# Architecture

[System overview](../../README.md) · [Setup](../README.md) · [Test results](HARDWARE_TESTS.md)

## Data flow

The ESP32 captures and transports audio; the server recognises speakers.

```mermaid
flowchart LR
    Mic["INMP441 / generator"] --> Capture["audio_capture_task<br/>Priority 2"]
    Capture -->|DATA, END, ERROR| Queue["PCM FIFO<br/>8 × 2060 B"]
    Queue --> Recorder["recorder_task<br/>Priority 2"]
    Button["GPIO35 ISR"] -->|notification| Recorder
    Recorder -. start / cancel .-> Capture
    Recorder --> WAV["LittleFS WAV"]
    WAV -->|HTTP multipart| API["Speaker recognition API"]
    API -->|decision and score| Recorder
    Recorder -->|"complete snapshot"| View["UI queue<br/>1 × 192 B, overwrite"]
    View --> UI["display_task<br/>Priority 1"]
    UI -->|"SPI DMA stripes"| LCD["ST7789"]
```

A valid recording requires every PCM block. UI snapshots may replace older ones:
the screen needs the latest progress, so a slow frame never creates a backlog
of drawing requests. Queue sizes above exclude kernel overhead.

## Ownership and concurrency

| Owner | Responsibility |
| --- | --- |
| [audio_capture_task](../components/audio_capture/audio_capture.c) | Read I2S or generate samples, convert to PCM16, send blocks and a terminal message. |
| [recorder_task](../main/recorder.c) | Own the session/file/upload; consume blocks, finish WAV and publish UI snapshots. |
| [display_task](../components/display/display.c) | Own the LCD/DMA; render the latest screen, amplitude and progress independently of file/network waits. |
| ESP-IDF tasks | Maintain Wi-Fi; publish IP readiness through an Event Group. |

Capture and recorder have 8 KiB stacks and priority 2; UI has a 6 KiB stack
and priority 1. No task is explicitly pinned to a core.
Recording and upload are sequential, so they share the recorder task.
Driver components live in [components](../components/); [main](../main/)
coordinates them. Pure C modules are also compiled by the host tests.

- **Requests:** a lock-free atomic gate admits one request from a task or ISR.
  It stays closed through upload and result display; extra presses are discarded.
  The ISR only debounces and signals work.
- **Messages:** notifications signal requests; the queue copies audio blocks.
  An early notification remains pending. Both waits suspend the calling task.
- **Completion:** the source stops before sending END/ERROR in the same FIFO as
  DATA. All 80,000 samples plus END are required. On failure, the recorder cancels
  capture and drains to the terminal message before accepting another request.
  DATA sends time out after 50 ms; terminal delivery waits for the draining consumer.

## Recording session

<details>
<summary><strong>From the button press to the displayed result</strong></summary>

```mermaid
sequenceDiagram
    actor User
    participant ISR as Button ISR
    participant R as recorder_task
    participant C as audio_capture_task
    participant F as LittleFS
    participant D as display_task / LCD
    participant API as Server
    User->>ISR: Press GPIO35
    ISR->>ISR: Debounce and atomically reserve a session
    ISR->>R: FromISR notification
    R->>F: Check space, open .part, write WAV header
    R->>D: Recording snapshot, 0 / 80,000 samples
    R->>C: Start notification
    C->>C: Start I2S and discard startup samples
    loop Until 80,000 samples are queued
        C->>R: DATA through FIFO, copied by value
        R->>F: Append PCM through 8 KiB buffer
        R->>D: Latest amplitude and sample count
    end
    C->>C: Stop and release I2S
    C->>R: END through the same FIFO
    R->>F: Flush buffer, close file, rename to WAV
    R->>API: Upload completed WAV
    R->>D: Upload progress, then server-wait snapshot
    API-->>R: Decision or request error
    R->>D: Result or retry-hint snapshot
    Note over R,D: UI renders independently while recorder holds the result, default 4 s
    R->>R: Finish session and reopen request admission
```

This shows successful capture/storage followed by an API request. UI arrows
publish snapshots without waiting for drawing; the display task may coalesce
updates. Capture and storage failures instead follow the cancel/drain paths
in the task diagrams below.

</details>

## Task control flow

These are the runtime loops after initialisation, without diagnostic-only
branches. Display calls publish complete snapshots without waiting for drawing;
short-lived screens may be coalesced. Screen names below refer to firmware
states; the [gallery](UI.md) shows their displayed text. Expand a task for its control flow.

<details>
<summary><strong>audio_capture_task — produce PCM blocks</strong></summary>

```mermaid
flowchart TD
    Wait(["Wait for start notification"]) --> Init["Reset counters and result<br/>Set 8 s capture deadline"]
    Init --> Source["Start I2S; discard 4096 samples<br/>or initialise generator pacing"]
    Source --> More{"Source OK and<br/>samples below 80,000?"}
    More -->|Yes| Guard{"Cancelled or<br/>deadline reached?"}
    Guard -->|No| Read["Read / generate up to 1024 samples<br/>Apply gain and convert to PCM16"]
    Read --> Ready{"Block ready?"}
    Ready -->|Yes| Send{"DATA copied to queue?<br/>Wait up to 50 ms"}
    Send -->|Yes| Count["Advance sample count<br/>Generator: wait for pacing tick"]
    Count --> More
    Guard -->|Yes| Fail["Record capture error"]
    Ready -->|No| Fail
    Send -->|No| Fail
    More -->|No| Stop["Final cancellation check<br/>Stop I2S if used; include stop errors"]
    Fail --> Stop
    Stop --> Terminal["Queue END on success, otherwise ERROR<br/>Wait for queue space"]
    Terminal --> Wait
```

Completion is based on the number of queued samples, not a five-second polling
loop. Read errors, DMA overflow, cancellation and send timeouts all lead to
ERROR. The source is stopped before either terminal message is delivered.

</details>

<details>
<summary><strong>recorder_task — own the session and result</strong></summary>

```mermaid
flowchart TD
    Wait(["Publish READY state<br/>Wait for admitted request"]) --> Prepare["Publish PREPARING<br/>Check space; open .part; write header"]
    Prepare --> Prepared{"File ready?"}
    Prepared -->|Yes| Start["Publish RECORDING<br/>Notify capture task"]
    Start --> Started{"Capture request accepted?"}
    Started -->|Yes| Receive(["Wait for queue message"])
    Receive --> Type{"Message type?"}
    Type -->|DATA| Write["Validate block<br/>Append PCM if valid"]
    Write --> Written{"Validation and write OK?"}
    Written -->|Yes| Receive
    Written -->|No| Drain["Latch error; cancel capture<br/>Discard DATA until END / ERROR"]
    Type -->|Other| Drain
    Type -->|END / ERROR| Finalise["Publish FINALIZING"]
    Finalise --> Complete{"Valid END, 80,000 samples<br/>and no session error?"}
    Complete -->|Yes| Finish["Flush, close and rename WAV"]
    Finish --> Finished{"File finalised?<br/>Generator: readback OK?"}
    Finished -->|Yes| Network{"API URL configured?"}
    Network -->|Yes| Upload["Publish UPLOADING; wait for IP<br/>Upload WAV; parse response<br/>Publish result, speech retry hint or error"]
    Network -->|No| Saved["Publish SAVED"]
    Prepared -->|No| EarlyError["Record preparation / start error"]
    Started -->|No| EarlyError
    EarlyError --> Finalise
    Drain --> Finalise
    Complete -->|No| Abort["Abort temporary file if present<br/>Publish recording error"]
    Finished -->|No| Abort
    Upload --> Return["Hold result, default 4 s<br/>Finish session; log diagnostics<br/>Reopen request admission"]
    Saved --> Return
    Abort --> Return
    Return --> Wait
```

Preparation/start failures skip queue draining because capture never started.
Once capture is running, consumer errors must drain through END/ERROR before
cleanup. An upload failure keeps the completed WAV and still returns to the
READY state (the start screen).

</details>

<details>
<summary><strong>display_task — animate without blocking recording</strong></summary>

```mermaid
flowchart TD
    Snapshot["Read latest UI snapshot without waiting"] --> Change{"Screen, content or upload phase changed?"}
    Change -->|Yes| Full["Redraw full scene in small bands"]
    Change -->|No| Regions["Redraw only animated regions"]
    Full --> DMA["Render RGB565 band; submit SPI DMA<br/>Wait for completion before reusing buffer"]
    Regions --> DMA
    DMA --> OK{"Transfer succeeded?"}
    OK -->|Yes| Delay["Wait until next 80 ms frame target<br/>Skip missed deadlines"]
    Delay --> Snapshot
    OK -->|No| Stop["Disable UI; retain DMA memory<br/>Audio/session tasks continue"]
```

The one-item queue stores complete snapshots, so `xQueueOverwrite` drops stale
telemetry without losing PCM or accumulating UI work. Capture has no dependency
on the display. The recorder derives 32 logarithmic amplitude bins from each
accepted PCM block; these show the time-domain envelope, not an FFT spectrum.
The UI smooths the envelope and targets 12.5 Hz, with lower priority than audio.
Flash operations can still delay frames; animation timing is best effort.

The pure C [scene renderer](../components/display/display_scene.c) is shared
with host tests. Partial redraws are tested against the exact full-frame result.

</details>

## Audio and memory

The microphone sends 24-bit signed samples in 32-bit I2S slots; one slot is
selected for mono. [Conversion](../components/audio_format/pcm16.c) removes
unused bits, applies integer gain before reducing precision, and saturates to
PCM16. Gain defaults to 1. Capture discards 4096 startup samples and reports
peak, RMS and clipping.

| Quantity | Calculation |
| --- | --- |
| Recording | 16,000 samples/s × 5 s = 80,000 mono samples |
| PCM / WAV | 160,000 B PCM + 44 B header = **160,044 B** |
| I2S clock | 16,000 × 2 slots × 32 bits = 1.024 MHz BCLK |
| Block / queue | 1024 samples = 64 ms; 8 messages × 2060 B = 16,480 B |

Other main allocations: 22,528 B of application task stacks, one 192 B UI
snapshot queue item, 8192 B file buffer, 8192 B I2S DMA data, 3840 B LCD stripe and
4097 B HTTP response body (4108 B including its struct). These exclude
allocator, kernel and driver overhead. The whole WAV is never buffered in RAM.

## File lifecycle

[Session states](../main/recorder_session.c) are
owned by the recorder:

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> RECORDING: Request admitted
    RECORDING --> DRAINING: Consumer detects an invalid block or write failure
    RECORDING --> FINALIZING: END / ERROR, or preparation / start failure
    DRAINING --> FINALIZING: END / ERROR received
    FINALIZING --> IDLE: Resources released and result hold complete
```

These are session states, not LCD labels. `RECORDING` includes file preparation;
`FINALIZING` includes file completion, upload and result display. In `DRAINING`,
the recorder cancels capture but keeps receiving until the terminal message
arrives, allowing the producer to stop even when the queue was full.

The recorder checks space for a WAV plus a 64 KiB reserve, then writes
`/audio/recording.wav.part`. Fixed duration allows the final header to be
written first. After complete PCM, flush and close, rename replaces
`/audio/recording.wav`. Failed sessions discard the temporary file and never
upload the previous WAV.

LittleFS removed SPIFFS's multi-second preparation delays. Writing the header
first also avoids a LittleFS copy of the file tail when patching offset zero.
Flash latency still varies: queue overflow rejects a session rather than
silently dropping PCM. A capacity check cannot guarantee later writes.

## API and LCD

Upload: `POST /authenticate`, multipart field `file`, filename `recording.wav`,
`audio/wav`, streamed in 1024 B chunks. Responses are limited to 4096 B and
parsed with cJSON. The [backend contract](../../speaker-auth/docs/ARCHITECTURE.md#esp32-integration)
includes user IDs and names alongside each score:

```json
{"authenticated":true,"matched_user":"demo","similarities":[{"user_id":1,"username":"demo","similarity":0.73}]}
```

The server's boolean controls the result. SCORE is the highest optional
similarity, rounded to four places; absent/empty scores display `SCORE --`.
The device applies no threshold. HTTP 200 with `authenticated:false` shows
NO SPEAKER MATCH and SCORE. A known HTTP 400 insufficient-speech reply shows
the amber MORE SPEECH NEEDED screen without a score: VAD rejected the recording
before inference. Other errors show a red screen with Wi-Fi/server/HTTP or
response details. The response is cleared before each IP wait, preventing a
previous HTTP error from being reused when the next connection fails.
Matched names must fit in 128 UTF-8 bytes. The backend returns all users'
scores, so large enrollments can exceed the response buffer.

The recorder waits up to 15 s for IP. HTTP has a 30 s application budget checked
between SDK calls and I/O timeouts up to 10 s, not a hard end-to-end deadline.

Only the UI task draws on the LCD. It waits for DMA completion before reusing
the 8-row stripe; unchanged regions stay in panel memory. There is no full
framebuffer. Ready has a decorative idle animation; recording uses real PCM
amplitude and sample-count progress. Upload progress counts WAV payload bytes;
after transmission a spinner indicates waiting for the server, not a local AI
prediction. Result cards show two name lines and SCORE for four seconds by
default; long names are shortened, with the full name in UART.

See the [display gallery](UI.md) for renderer previews of each screen.

## Explanations and examples

<details>
<summary>Why request admission uses compare-and-exchange</summary>

Separate check and assignment allow two callers to accept one available slot:

1. A reads the shared flag as `true`, then is preempted.
2. B also reads `true`, sets `false` and sends a notification.
3. A resumes and sends another notification based on its earlier check.

[recorder_request](../main/recorder.c) combines check and reservation:

```c
bool expected = true;
if (!atomic_compare_exchange_strong(&request_available, &expected, false)) {
    return ESP_ERR_INVALID_STATE;
}
xTaskNotifyGive(recorder_task_handle);
return ESP_OK;
```

The flag is shared; each call has its own `expected`. Only one caller can
change `true` to `false`. Success returns `true` even though the flag becomes
`false`. The recorder reopens it after the whole session finishes.
`volatile` cannot make separate operations atomic or provide synchronisation.

</details>
