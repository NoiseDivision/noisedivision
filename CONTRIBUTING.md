# Contributing

Thanks for wanting to help. You don't need to write code: a good bug report or idea is just as useful.

## Bugs and ideas

[Open an issue](https://github.com/noisedivision/noisedivision/issues/new/choose) and fill in the form, or write to noisedivision@proton.me.
Common problems are answered in the [FAQ](https://noisedivision.net/contact/#faq).
Security problems: see [SECURITY.md](SECURITY.md), not a public issue.

## Code

1. For anything bigger than a small fix, open an issue first, so we agree on it before you spend time.
2. Fork the repository and make a branch.
3. Build the plugin you change (CMake and a C++ compiler; the first run downloads JUCE):

   ```
   cmake -S plugins/SHEAR -B build/SHEAR
   cmake --build build/SHEAR --config Release
   ```

4. Run its tests, if it has any (`plugins/<NAME>/tests`), and try it in a DAW.
5. Open a pull request that says what changed and how you tested it.

**Please keep in mind**

- One change per pull request.
- The sound of existing projects must not change: a session saved with an older version has to sound the same.
- No memory allocation, locks or file access on the audio thread.
- Don't rename or remove parameters.
- No code, samples, pictures or fonts whose license doesn't fit the AGPL v3. Say where anything borrowed comes from.
- No real product, studio or artist names in the plugins.

The maintainer reviews every change before it goes in, and approves every release by hand.

## License

By contributing, you agree that your work is published under this repository's license, the [GNU AGPL v3](LICENSE), and
that you have the right to publish it. [NOTICE.md](NOTICE.md) says what the license covers.

Everyone taking part follows the [code of conduct](CODE_OF_CONDUCT.md).
