# Player patch notes for itch.io

Every player-facing Bit Titans and Dangerous Cavern release needs versioned patch notes. Local builds, CI retries and server rehearsals do not need separate posts.

## Before building a release candidate

1. Run `butler status neotions/bit-titans:windows` or `butler status neotions/dangerous-cavern:windows`. Record the last completed version, channel and build ID. Compare the candidate with that player build, including changes since any intervening prereleases.
2. Save the draft in `games/<game>/patch-notes/<version>.md` using the game's directory and version. Start with what players can do, where to find it and any update or multiplayer requirements. Include meaningful fixes, balance values and known limitations. Keep spoilers, internal diagnostics and private server data out of the post.
3. Check each claim against the candidate and its tests. Match the version in the title, executable, package and build record. Review the draft before the release push so copy edits do not require a second binary build. See the [Bit Titans 0.23.2 draft](../games/bittitan/patch-notes/0.23.2.md).

## When publishing

1. Follow the game's [Bit Titans](../games/bittitan/ITCH.md#promote-a-tested-commit) or [Dangerous Cavern](DANGEROUS_CAVERNS_DEPLOYMENT.md#publish-and-verify) release procedure. Keep the draft unpublished until Butler shows the intended version and a completed build on the target channel. Confirm the live service separately before announcing multiplayer availability.
2. With authorization to post, use the itch.io project dashboard to publish the notes as a devlog. Use the first heading as the title. Update an existing post for the same release instead of duplicating it. A Butler upload or GitHub release does not create this post.
3. Open the published post as a reader with the intended access. Verify the title, body, formatting and any links. Record the post URL, version, channel, build ID and source commit in the release handoff.

If the build, server or post is pending, report each state separately and link the saved draft. If only the post failed, retry the post without rebuilding or republishing the binaries.
