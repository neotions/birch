# Birch type shortlist

> Archived type exploration. See [0.5.6 HUD readability](RELEASE_0_5_6.md) for the current decision: proportional gameplay text and optional Berkeley Mono for diagnostics.

The current readable fallback stays until a face is picked. These five can be redistributed with Birch on Windows, macOS, Linux and the web under SIL OFL 1.1; preserve the upstream copyright and license with any shipped files. Check reserved font names before modifying a font, especially IBM Plex. Do not fetch fonts from the game at runtime. Package the chosen source and license, then generate a native atlas and serve a local WOFF2 on web.

| Face | Why it fits | Publisher specimen / license |
| --- | --- | --- |
| **Nunito Sans** | Warm without looking childlike. My first choice for names, interactions and menus. | [Specimen](https://fonts.google.com/specimen/Nunito+Sans) · [License](https://github.com/google/fonts/blob/main/ofl/nunitosans/OFL.txt) |
| **Atkinson Hyperlegible Next** | Distinct similar-looking characters at small sizes; strongest if one face must also serve F3 and coordinates. | [Braille Institute overview](https://www.brailleinstitute.org/freefont/) · [License](https://github.com/googlefonts/atkinson-hyperlegible-next/blob/main/OFL.txt) |
| **Rubik** | Rounded corners echo the block world; stronger character for short names and keys. | [Specimen](https://fonts.google.com/specimen/Rubik) · [License](https://github.com/googlefonts/rubik/blob/main/OFL.txt) |
| **Work Sans** | Unfussy and clear; stays out of the way in a long settings or telemetry panel. | [Specimen](https://fonts.google.com/specimen/Work+Sans) · [License](https://github.com/google/fonts/blob/main/ofl/worksans/OFL.txt) |
| **IBM Plex Sans** | A crisp, slightly technical contrast to the scenery, especially for debug readouts. | [Publisher specimen](https://www.ibm.com/plex/) · [License](https://github.com/IBM/plex/blob/master/packages/plex-sans/LICENSE.txt) |

Open [the side-by-side sample](birch-font-specimens.html) locally in a browser. The optional preview fetches the five display fonts from Google Fonts; the game never does. Preview with the same text, sizes and cards. Judge the name first, then the F key and signed coordinates across DPI settings. If two faces feel equally good, use one family with tabular numerals wherever available; do not add a second font just for F3.
