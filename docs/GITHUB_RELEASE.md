# Publication checklist for eyakens

The prepared repository and release archives are local only. Nothing has been
committed, pushed or published automatically.

1. Review `dist/releases/v1.0.0/` and its `SHA256SUMS.txt`.
2. Review the generated `v1.0.0-*` source folder under `dist/github-ready/`.
   Use that directory, not the entire development workspace, for a new GitHub
   repository. Keep the original upstream tree/notices intact.
3. Read `LICENSE_SCOPE.md`, `THIRD_PARTY.md` and `AI_DISCLOSURE.md`.
   The author's chosen MIT license covers original port code, not all assets.
4. Review the release verification summary and remaining hardware checks.
   If publishing before exact-version physical testing, keep the experimental
   DDNet and hardware-verification caveats visible in the description.
5. After review, create a repository under the account/name you choose.
   Commit the clean snapshot and tag it `v1.0.0`.
6. Create a GitHub release titled **Teeworlds 3DS 1.0.0**.
   Use `docs/RELEASE_NOTES.md` as the description and upload the files listed
   in the release directory's checksums. The source archive must correspond
   to the same source tree as the binaries.
7. Do not upload the development `build`, `dist/sdcard`, raw `docs/testing`,
   emulator directories, hardware dumps, private logs or DSP firmware.

The CIA contains its immutable assets. Do not tell CIA users to download a
separate commercial game or copy an external `data` directory.
Keep installation/update and SD backup instructions visible.

Before calling this a fully hardware-verified release, test the exact CIA on
Old and New hardware: update/install, launch, online play, quick Kill/Respawn,
emotes, settings, sound and START+SELECT return to HOME Menu. Record observations
separately from emulator tests; do not claim hardware FPS based on emulation.
