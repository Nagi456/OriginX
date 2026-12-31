# OriginX cape data

User supplied OriginX_Capes_HD.zip on 2026-11-07, SHA256 B069A69C7D2B9B69CBF0E5948F2C05CC2E46EDE79CD891113DE4ADC004F56243.
Original: OriginX_Capes_HD.zip from the user's Downloads folder (3006518 bytes).

Stored here: Founding and Supporter 2048x1024 PNG atlases, original Japanese README, and 820x650 preview. Atlases use standard 64x32 cape UV scaled by 32. No conversion or image editing performed. ZIP also contains Blockbench bedrock models (one element each, embedded textures), 320x512 back views and flat artwork; these remain in original ZIP.

Published in r53 for 26.51.1 and 26.60.5 (2026-11-08): Closet has independent Skin/Cape sections, trial Founding/Supporter choices and account-cape restore. HUD-only RCDATA embeds these original PNGs; WIC scales to a standard 64x32 native cape on first use, keeping only 8KB RGBA per design. Original HD assets stay unchanged. SkinRequest v2 carries independent edits into the existing private native skin-object lifecycle, with saved choices and migration of v1 saved skins. Classic humanoid skins only for this trial; persona/custom geometry is rejected rather than flattened. Compilation, regression tests and public-file hash verification passed; actual in-game equipment/appearance remains unverified. See AGENTS.md and TODO.md for the current status and precautions.

Product decision explicitly requested by the user: capes should become purchasable in the future. This trial does not implement payment, a shop, account entitlements or purchase enforcement. Add those after equipment works; do not mistake a local selection for proof of ownership. Server/client policies may affect how other players see a custom cape.

2026-11-23: cape_art.py enlarged the Founder, Patron, Creator and Moderator emblems and frames, and generated the Partner and Developer atlases.
2026-12-31: cape_designs.py draws Eclipse, Aurora, Royal and Crimson (109..112, every member). Original art, no game pictures.
