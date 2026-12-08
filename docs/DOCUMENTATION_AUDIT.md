# Birch documentation audit

> Historical December 7 audit. The current review starts at [0.5.6.1](RELEASE_0_5_6_1.md).

**Audit date:** December 7, 2026. **Recommendation:** use the native GitHub Wiki tab as the handbook and navigation. Keep versioned contracts, commands, research, and verification next to the code that proves them.

## What I checked

- Active Windows checkout (CMake version 0.4.7.3-alpha): 48 Markdown files in the root, docs and wiki directories, including seven existing wiki-source pages. This is a mixed working checkout, not a release snapshot.
- Public `main` at `3df327979dbf7bb52aa9dc241f4a376e475d14b2`: CMake version 0.4.5.3, the seven Markdown wiki-source files, and the separate `main-alpha.yml` workflow. The latest-release endpoint did not return a release and the release listing was empty when checked; this does not establish CI status.
- GitHub reports `neotions/birch` is public and `has_wiki: true`. The public /wiki URL redirected to the repository; no public Home was observable. GitHub's documented bootstrap is to create the initial page in its UI before using the separate wiki Git repository.
- A local scan found 89 relative inline file links; no file targets were missing. Nine links cross from `wiki/` to `docs/` or `engine/`. They work in the source tree but will not target those files if copied verbatim into the native Wiki. The scan did not certify heading anchors, image URLs, or all external links.

## Findings, in priority order

| Priority | Evidence | Fix |
| --- | --- | --- |
| P0 | The README opens with **Birch 0.0.1**, then leads with an old Fabric Linux package. Public main is 0.4.5.3; the Windows preview is 0.4.7.3. The project handoff still calls 0.4.4.1 current. | Drop hardcoded current-version labels from evergreen prose. Give Windows World Playtest the first path, label Fabric as a separate demo, and link Releases. Clearly separate public main, a published build (if one exists), and local preview. |
| P0 | The current “developer wiki” link opens a folder, not a native Wiki. Nine wiki-to-tree relative links need rewriting. | Start with a small native Home and sidebar. Use absolute GitHub source links for cross-repo destinations and wiki slugs for wiki pages. Do not wholesale copy the folder. |
| P1 | The old playtest guide sends Mountain Vista visitors from a trailhead to a summit; the current local picker describes a deck above a valley trail. The local picker also includes The Laboratory and Hazardous Realm, while wiki Home describes only three choices. README rules out interactive editing, controllers, and projectiles; terrain edits and controller prompts already appear in the shipped 0.4.5 notes, and the projectile lab is in the later local preview. | Replace the stale route and add a version-aware world table. Document controls by executable and release, not as one universal list. |
| P1 | README and Packaging still use versioned Fabric filenames and older launcher assumptions. The public branch includes distinct native checks and alpha workflows; the local workflow snapshot differs. | Describe latest published assets by linking to Releases; keep the command reference in Development/Packaging. Report actual CI, native GPU verification, and clean-machine testing separately. |
| P1 | Architecture is still titled “0.0.1 architecture and boundaries”; the current World contract is in the 0.4.5 release notes, detailed research, and source. The research materials have useful limits that a generic summary would erase. | Write a short current architecture orientation. Link the actual terrain, entity, event, rendering, and game-content contracts. Label architectural proposals, shipped behavior, and measurements distinctly. |
| P2 | The frame paper is still labeled a working manuscript; old predictive streaming, movement, and distant-terrain material spans experiments and proposals. | Index these under Research, not as existing features. Keep pinned code links and measured-vs-proposed labels. Do not imply `Anatomy of a Birch Frame` or its planned audio measurements have shipped. |

## Where each kind of documentation belongs

| Wiki page | What it should answer | Canonical material to keep in the main repository |
| --- | --- | --- |
| Home | What is Birch? Where do I start? | README, source, GitHub Releases |
| Build and Playtest | Which executable? Which command and test? How do I record a trace? | Development, Testing, Packaging, Cross-platform and Windows build script |
| Engine and Game Boundary | What does Birch own versus what does a game define? | Engine public headers, release notes, Architecture, and a current contract summary |
| Worlds and Streaming | What is a World? Who owns collision, cartography and distant views? | 0.4.5 World foundation, world research, terrain contract tests, current world guide |
| Releases and Verification | What actually shipped and how was it verified? | GitHub Releases/Actions and versioned release notes |
| Research | What was measured, proposed, or deliberately deferred? | World storage, hit queries, slide, predictive streaming, and frame-paper sources |

Use one home for each fact. The Wiki orients a reader, while source-tree documents are reviewed in the same change as behavior. Keep `AGENTS.md` short and treat historical release notes as records, not live manuals. For the first publish, use only files verified on public main; add local 0.4.6–0.4.7.3 content after it lands. No sync workflow or second editable copy is needed initially.

## Native Wiki rollout

1. Review and save the Home draft below on the repository's Wiki tab. This is a public change, even though it does not modify main.
2. Add the sidebar and the first two pages (**Build and Playtest**, **Engine and Game Boundary**). Each starts with a practical answer, then links to the canonical source.
3. Before switching README's link, check the Wiki and every sidebar link signed-out. Verify the Windows command from the canonical checkout and distinguish a built executable from an uploaded release asset.
4. Add a short checklist to future releases: update touched contracts, link evidence, and remove any superseded “current” pointer.

GitHub reference: [About wikis](https://docs.github.com/en/communities/documenting-your-project-with-wikis/about-wikis) · [Manage wiki pages](https://docs.github.com/en/communities/documenting-your-project-with-wikis/adding-or-editing-wiki-pages).

## Ready-to-paste Home draft

> **Birch** is a native C++20 voxel engine. The Windows World Playtest exercises the engine across several worlds. Fabric: The Tideline is a separate movement-course demo, not the engine.
>
> **Start here:** [Get a release](https://github.com/neotions/birch/releases) or [build from source](https://github.com/neotions/birch/blob/main/docs/DEVELOPMENT.md). Use the [native playtest guide](https://github.com/neotions/birch/blob/main/docs/NATIVE_WORLD_PLAYTEST.md) for the launcher and tracing workflow. The version on your title screen identifies the build you're running.
>
> **How the engine is put together:** [Public engine contracts](https://github.com/neotions/birch/tree/main/engine/include/birch), [World foundation](https://github.com/neotions/birch/blob/main/docs/RELEASE_0_4_5.md), and [verification and acceptance](https://github.com/neotions/birch/blob/main/docs/TESTING.md).
>
> **Research in progress:** [What a World Is in Birch](https://github.com/neotions/birch/blob/main/docs/BIRCH_WORLD_RESEARCH.md) and the [working Anatomy of a Birch Frame manuscript](https://github.com/neotions/birch/blob/main/docs/ANATOMY_OF_A_BIRCH_FRAME.md). Research documents record proposals and measured evidence; they are not feature lists.

**Publication state:** local audit and draft only. No repository, branch, release, or Wiki setting was changed.
