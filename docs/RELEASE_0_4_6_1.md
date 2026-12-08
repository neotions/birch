# Birch 0.4.6.1 Alpha

In The Laboratory, use **M** to locate **Combat Room**, beside the existing Hit Lane in Environment. The practice items are already in the Lab hotbar. Press **3**, **4**, or **5** (or scroll) to equip and **left-click** to use.

- **Marksman Rifle:** instant point query, 40 Health damage.
- **Slingshot:** a visible, nearly flat traveling pellet, 15 Health damage.
- **Water Balloon:** a slower, high lob. It makes the dummy Wet without doing damage or colors the exact solid voxel it hits blue. No particles. The color is session-local, not a terrain material change.

The three practice dummies are separate entities with Health and Wet. Look at a dummy to see both values; aim at the button beneath it and press **F** to restore just that dummy. Reset uses the shared interaction event and a Lab-specific handler. The Lab-wide reset clears practice state and blue blocks; leaving the world discards it. **F3** identifies the last resolved contact. The other worlds do not equip these Lab items.

The engine resolves point contacts through its shared terrain/entity query. Lab rules interpret those contacts, and the renderer only presents their results. Inventory consumption, combat against other characters, and new particle effects are outside this release.
