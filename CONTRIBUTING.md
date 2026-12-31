# Contributing

Bug reports and ideas are welcome as issues. For a bug, add your Linux version, the interface, PulseAudio or PipeWire
(`pactl info`), and what you did. Remove serial numbers and your user name from anything you paste.

## Code
```sh
scripts/setup.sh        # once: format and lint tools, and checks before every commit
cmake --preset debug && cmake --build --preset debug && ctest --preset debug
scripts/format.sh && scripts/lint.sh
```

- Talk about larger changes and new libraries in an issue first.
- Changes to sound need tests. The rules for the audio thread are in [.claude/rules/dsp.md](.claude/rules/dsp.md), and
  hold for people as well: nothing that can wait, allocate or click.
- Layers only point one way: `ui -> app -> engine -> dsp`. A test checks it.
- Say what you measured and what you heard, separately.
- Audio files and recordings only with a licence that allows sharing, listed in [THIRD_PARTY.md](THIRD_PARTY.md).

Contributions are published under the project's licence, [AGPLv3](LICENSE). `CLAUDE.md` and `.claude/` are instructions for
the AI assistant that much of this code was written with. You do not need it.
