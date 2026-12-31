# ai-voice

Voice assistant for the Waveshare ESP32-S3-ePaper-1.69-ER2. Press KEY and ask
something: the answer is read out. The selected image decides the voice.

![Four finished devices in black, white, green and blue printed housings, each showing a portrait](doc/images/ESP32S3-AI-Voice.png)

```
board: microphone --> LiteLLM: whisper-1 --> board --> LiteLLM: language model
board: speaker    <-- LiteLLM: tts-1     <-- board <--
```

## Required servers

The board only records, plays and displays. These three services are not part of this
project: you have to run them yourself, and the board must be able to reach them over WiFi.

| Service | Task | Model name in our setup |
| --- | --- | --- |
| LLM | answers the question | any chat model, set as `llm_model` |
| [Whisper](https://github.com/openai/whisper) | speech to text (STT) | `whisper-1` |
| [Piper](https://github.com/OHF-Voice/piper1-gpl) | text to speech (TTS) | `tts-1` |

We use the [LiteLLM](https://github.com/BerriAI/litellm) proxy, which offers all three at one
address with one API key. `whisper-1` and `tts-1` are the names we gave the models there: the
proxy forwards them to a Whisper and a Piper server. Other names work too, set them as
`stt_model` and `tts_model`.

LiteLLM is not required. `whisper_url` and `piper_url` can point to separate servers, as long
as each one offers the OpenAI-compatible API over plain http: `/chat/completions`,
`/audio/transcriptions` and `/audio/speech` (16-bit mono WAV).

Running Whisper on a CPU can noticeably delay the answer, because the whole recording has to
be recognised before the LLM is asked. A GPU or a smaller Whisper model shortens the wait.

## Setup

1. Upload (esp32 core 4.0.0, no extra libraries), from this folder:

   ```bash
   arduino-cli compile
   arduino-cli upload
   arduino-cli monitor -c baudrate=115200
   ```

   If the port is not `/dev/ttyACM0`, add `-p PORT` (see `arduino-cli board list`).
2. At the first start the board creates `config.txt` and `README.txt` (a user guide)
   on the SD card, both in English. Enter WiFi (2.4 GHz), `llm_url`, `llm_api_key` and
   `llm_model` in `config.txt` and restart the board.

`SD-Card/` is an example: copy its contents to a FAT32 card and fill in `config.txt`. Do not
commit the filled-in file, it contains your WiFi password and API key.

## Housing

[`doc/3DPrint/ESP32S3-AI-Voice.3mf`](doc/3DPrint/ESP32S3-AI-Voice.3mf) contains the
3D-printable housing: body, cover ("Deckel") and three buttons on one plate. The project
was made with Creality Print for a K2 Pro: PLA, 0.4 mm nozzle, 0.2 mm layers, no supports.
The housing has [its own license](#license). You can find it for easy printing on [CrealityCloud](https://www.crealitycloud.com/model-detail/6b35a071ade33a2803398cd5)

## Settings

`config.txt` on the SD card holds all settings: WiFi, URLs, API key, models, language,
voices, prompt and volume. The board never changes an existing file; delete it to get a
new one. `config.h` contains the defaults for new files and for empty settings. It
deliberately contains no addresses, keys or passwords, so the board needs the card. WiFi password and API key are readable on the card.

`language` is `en` (default) or `de` and switches speech recognition, answers and voices
together.

## Controls

| Button | Serial | Action |
| --- | --- | --- |
| BOOT, short | `n` | next image of the same group (`f_` or `m_`) |
| BOOT, long | `g` | switch between `f_` and `m_`, image and voice |
| KEY, short | `k` | ask a question after the beep; it ends after a pause of 1.5 seconds or with another press, confirmed by a second beep |
| KEY, long | `l` | continuous listening on or off; three rising tones confirm "on", three falling tones "off" |
| | `?question` | ask without the microphone |

There is no time limit, but the memory is full after about two minutes of speech; the
question is then sent as it is.

Long means about one second. Any button interrupts an answer. Two low beeps mean that
something failed or nothing was understood; the serial monitor shows the reason.

Without WiFi there is a high and a low tone, then "WiFi issue", and the display shows the
reason. This happens 15 seconds after a start without connection, and later when a
question needs the connection. The board keeps trying and brings the image back
once it is connected.

Continuous listening answers everything that sounds like speech, including a television,
and sends those recordings to the speech server.

The voice changes at once, the display follows about 20 seconds later. Changing the
image starts a new conversation; otherwise the last six questions are remembered.

## Power key

Holding the power key for about 6 seconds switches the device off. If a board loses power
every 6 seconds by itself, its power key is probably stuck. As a workaround, set
`IGNORE_POWER_KEY` in `config.h` to 1 and upload again: the key is then ignored, and only
unplugging the power switches the device off.

## Images and voices

Images are read from the top folder and `/img` of a FAT32 card: `.jpg`, `.png` and
uncompressed `.bmp`. PNGs and progressive JPEGs need a lot of memory, so very large
ones are skipped. Images with neither prefix are only shown if there are no `f_` and
`m_` images, and use the female voice.

| File name | Setting | English | German |
| --- | --- | --- | --- |
| `f_...` | `voice_female_en`, `voice_female_de` | `alloy` | `nova` |
| `m_...` | `voice_male_en`, `voice_male_de` | `onyx` (German accent) | `onyx` |

If the server rejects a voice set in `config.txt`, the default above is used instead.

## License

Copyright (c) 2026 Sebastian Lange. Free for noncommercial use, as long as the name stays:

| Part | License |
| --- | --- |
| Code | [PolyForm Noncommercial 1.0.0](LICENSE.md). Pass on the license and its "Required Notice" line with every copy. |
| Housing in `doc/3DPrint` | [CC BY-NC 4.0](doc/3DPrint/LICENSE.txt), see [how to give credit](doc/3DPrint/README.md) |
| Pictures in `doc/images` and `SD-Card` | [CC BY-NC 4.0](doc/3DPrint/LICENSE.txt), credit "Sebastian Lange". The portraits are AI-generated. |
| Third-party code, see below | its own license, which stays in force |

### Third-party code

| Files | Origin | License |
| --- | --- | --- |
| `src/esp_codec_dev` | Espressif, from Waveshare's example `03_Audio_Test`; `audio_codec_ctrl_spi.c` removed | [Apache 2.0](licenses/Apache-2.0.txt) |
| `src/codec_board` | Espressif, from the same example; one include removed in `codec_init.c` | [Espressif MIT](licenses/Espressif-MIT.txt), only for use on Espressif chips |
| `src/stb` | [nothings/stb](https://github.com/nothings/stb) | MIT or public domain, text at the end of the file |
| `epd.cpp` | register sequence from Waveshare's example `05_SD_Test` | [Apache 2.0](licenses/Apache-2.0.txt) for that part |
| `font.h` | bitmaps of DejaVu Sans Mono Bold | [Bitstream Vera](licenses/DejaVu-Fonts.txt) |

The build also uses the Arduino core for the ESP32, which is not part of this repository
and largely under the LGPL 2.1. Its terms matter if you distribute compiled firmware.
