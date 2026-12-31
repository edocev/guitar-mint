# Security

Please report a weakness privately: on GitHub, open the **Security** tab and choose **Report a vulnerability**.
Do not open a public issue for it. This is a hobby project, so an answer can take some days. Only the newest version
is maintained.

## What to know
- The app never goes online and runs without special rights.
- It opens files that others may have made: `.nam` captures and audio files. They are checked before use, and damaged ones
  are refused, but the libraries that read them are not sandboxed. Open only files from sources you trust.
- It asks the sound server for an extra output and an extra microphone while it runs. Every program of the same user can
  hear these, as with any other sound on a Linux desktop.
- Libraries are downloaded at fixed versions and checked by SHA-256 before the build.
