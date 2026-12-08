# Skill icons

Open `preview/hotbar.png` for the 960×540 bottom-center HUD. `preview/recovery.png` is a cropped, looping 25-frame APNG: all six skills start gray and recover color clockwise from twelve o'clock. Composite `01_base.png`, `02_recovery.png`, then `03_keys.png` with ordinary straight-alpha source-over to reproduce the still. The keycaps never dim. D and F are labeled reserved slots with no artwork or recovery.

`icons/` contains the six clean 768×768 RGB sources without keycaps or UI frames. Top row: Q single slash, W wide sweep, E piercing thrust, R fire pillar. Bottom row: A spinning slash, S fireball, D/F reserved. `manifest.json` records filenames, dimensions and source SHA-256 digests.

## Rebuild (PowerShell, in this folder)

```powershell
$py = "$env:LOCALAPPDATA/Comfy-Desktop/ComfyUI-Installs/ComfyUI/ComfyUI/.venv/Scripts/python.exe"
& $py -B generate.py
python -B preview.py
```

Generation uses the installed SDXL base 1.0 checkpoint, no LoRA or external images. `generate.py` draws six original seeded silhouette guides, then runs local ComfyUI img2img (24 steps, DPM++ 2M/Karras, CFG 6, denoise 0.64). Per-skill prompts and seeds are in the script. Override `COMFY_ROOT` and `COMFY_MODELS` if necessary. Tested on RTX 5070 Ti with ComfyUI e6515b16ed360b01bd6548bffaca193f88f181fb, torch 2.12.1+cu130, NumPy 2.5.2, Pillow 12.3.0. Different GPU/software builds may change pixels. The preview was composed with Pillow 13.0.0 and Windows Consolas Bold. Run `preview.py` alone to rebuild and check the HUD without sampling new art. No Unreal import or runtime dependencies.
