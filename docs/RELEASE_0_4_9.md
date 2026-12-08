# Birch 0.4.9 Alpha: Animation foundation

Block geometry stays blocky; presentation is free to rotate and move it continuously. Terrain, collision, item usage and battery drain still advance on the simulation clock.

- `birch/animation.hpp` exposes typed two-key tracks and an interruptible, analytically sampled playback phase. Numeric tracks can be linear, eased or stepped, and boolean tracks are stepped. One phase can drive several tracks.
- A game can start a transition from a committed event handler or drive it from committed state. The demo samples the latter so a frame need not consume or replay gameplay events. Animation sampling is read-only with respect to the simulation. A replay, dropped frame, or repeated sample cannot use an item or toggle a switch.
- In The Laboratory, the original lever physically pivots about its base and its indicator eases to the committed state. F still invokes the original interaction rule. Its targeting bounds have not changed.
- A held flashlight's evaluated lens pose feeds both the foreground model and its world-space spotlight. Toggle with the established controls. A second toggle starts from the current pose and brightness. Stowing or running out of charge cuts the beam immediately; only a normal toggle fades out.

This first slice deliberately does not include animation-driven collision, a timeline callback protocol, skeletal animation, explosion animation, or an authoring UI. Game-specific timing and tracks live under `games/birch_demo`; they are not built into the engine playback API.
