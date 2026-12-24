# 13. The sample with other libraries is off by default

Status: accepted (2026-12-24)

## Context

The library and the tool have no third-party code. The sample `screen_and_music` shows
the library in a real program: a Rakit UI screen and music with Rakit Audio, from one
pack. So it needs both libraries, SDL3 for the window and the audio device, and code that
connects them to Rakit Pack.

Options for the build of the sample:

- A. A CMake option of its own, off by default. It downloads fixed releases.
- B. As A, but on when SDL3 is on the computer.
- C. A repository of its own.

Options for the graphics:

- D. The SDL3 GPU backend of Rakit UI.
- E. The OpenGL backend of Rakit UI.

## Decision

Options A and E.

1. The option is `RAKIT_PACK_BUILD_SCREEN_SAMPLE`. With option B, the same command would
   download other libraries on one computer and not on the next one.
2. The sample uses released versions only, and CMake checks the SHA-256 of each download.
   So a change in another library cannot break the build of this one.
3. The sample is in this repository, because its test finds problems of a change in the
   library before the merge. A CI job builds and tests it on Linux and Windows. The other
   jobs build the library and the tool with no other library, as before.
4. The connecting code is in two files with no other code, `ui_files.c` and
   `audio_files.c`, so that a developer can copy them. It is example code: it has no
   stable API, and no library contains it.
5. The OpenGL backend needs no shader compiler, so the build downloads less. OpenGL 3.3
   also draws on a CI runner with no GPU.
6. The loading thread is code of the sample. The library makes no threads
   ([ADR 0010](0010-many-threads-with-one-context.md)).

## Consequences

- A new release of Rakit UI or Rakit Audio needs a change of the version and the SHA-256
  in `samples/screen_and_music/CMakeLists.txt`.
- The sample does not run on macOS: Rakit UI does not support OpenGL there.
- Rakit UI 0.6.0 gives a path with `..` to the file functions as it is in the file, for
  example `ui/../fonts/a.ttf`, and Rakit Pack refuses it. So the fonts and the images of
  the sample are below the folder of its HTML file.
