# Black Hone — Manny motion study

Play BlackHone_Manny.mp4 at 30 fps. The first nine frames hold the initial pose; source samples 0–30 then play the one-second attack without retiming, followed by an end hold. The looping GIF uses the same edit. Strike_sheet.jpg is decoded from movie frames 9, 17, 20, 21, 23 and 39 (zero-based).

Source: the project's SKM_Manny_Simple and MM_Attack_01, copied with their mannequin tree to an isolated content-only project. UE confirmed a shared SK_Mannequin and exported the skin and clip separately. The animation FBX supplied only an armature/action; the rendered mesh came only from the Manny FBX. UE warned about an optional full SKM_Manny reference. No full Manny mesh was substituted. Blender uses studio pewter materials, not original UE material instances. Root travel is preserved; a static camera shows the advance.

Local arjun988/blender-skills decisions:
- animation: retain the authored anticipation, root movement and recovery. Sample both wrist heads in world space rather than guessing a contact pose. Right-hand speed crosses 36% of its peak on samples 9–14. Peak at sample 12. Speeds in checks.json are for the uniformly normalized preview (1.70 m posed height); they are not gameplay telemetry.
- vfx-fx: sweep a short four-band ribbon along the recent right-wrist track and orient its cross section with the right forearm. The leading section grows as older sections expire. The trail clears during follow-through; no target-hit burst is implied.
- dark-gritty-mood: use dark scale steel and oxide at the edge opposite the pale honed lip, with warm rim light and a slate floor. Keep the camera still so the metal edge and fist are readable against the torso.

checks.json records original uasset SHA-256s (verified against scratch copies), original package IDs, mesh counts, posed bounds, both hand tracks and speeds, and the encoded MP4 metadata. Both the MP4 and GIF decoded successfully. This is an offline Blender render, not a gameplay integration.
