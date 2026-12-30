AI VOICE - voice assistant with images
======================================

The device shows an image from this card and answers spoken questions.
The image decides whether a female or a male voice answers.


FIRST START
-----------
Open config.txt on this card and enter at least:

  wifi_ssid, wifi_password   your WiFi network (2.4 GHz)
  llm_url                    address of your OpenAI-compatible server
  llm_api_key                its API key, if it needs one
  llm_model                  name of the language model

The server must also offer speech recognition and voices. If other servers do
that, enter them as whisper_url and piper_url with their API keys. Then restart
the device.


IMAGES
------
The start of the file name selects the voice:

  f_...   female voice, for example f_anna.jpg
  m_...   male voice, for example m_paul.png

- Put the images directly on the card or in the folder "img".
- Formats: .jpg, .png and uncompressed .bmp (24 or 32 bit).
- 400 x 400 pixels is ideal. Other sizes are cropped to a square. The display
  is round, so the corners of the square are not visible. Very large
  PNGs and progressive JPEGs do not fit into the memory and are skipped.
- Images without f_ or m_ are only shown if there are no f_ and m_ images.
- The order is alphabetical.
- The card must be formatted with FAT32 (not exFAT).


BUTTONS
-------
BOOT short  next image of the same group (f_ to f_, m_ to m_)
BOOT long   switch between f_ and m_, both image and voice
KEY short   ask a question: speak after the beep. The recording ends after a
            pause of 1.5 seconds or when KEY is pressed again. A second beep
            confirms the end. Two low tones instead mean that no speech was
            heard, so nothing is sent.
KEY long    switch continuous listening on or off. Three rising tones mean
            on, three falling tones mean off.

"Long" means holding the button for about one second. Any button interrupts an
answer. The voice changes at once, the image takes about 20 seconds.

Continuous listening answers everything that sounds like speech, including
conversations or a television in the room. The recordings are sent to the
server entered in config.txt.


SETTINGS
--------
All settings are in config.txt: WiFi, servers, language, voices, volume.
Restart the device after a change. If you delete config.txt, the device creates
a new one with default values at the next start. The same applies to this file.

Caution: anyone with this card can read the WiFi password and the API key.


TROUBLESHOOTING
---------------
High tone, low tone, "WiFi issue": there is no WiFi connection. The display
shows the reason. The device keeps trying and brings the image back once it is
connected.

Two low tones: something else went wrong or nothing was understood. Often the
server cannot be reached, or its address, key or model in config.txt is wrong.
The serial monitor (115200 baud) shows the exact reason.
