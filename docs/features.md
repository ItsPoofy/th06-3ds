# New features and settings

## 3D stereoscopic mode

Use the 3D slider to adjust stage depth. Bullets and the HUD stay at screen level.

## Custom Practice

Practice Start offers Regular Practice for full-stage runs with recorded
scores, and Custom Practice for choosing a starting section, spell card, or
attack phase with your own resources and score. Custom Practice is based on
[thprac](https://github.com/touhouworldcup/thprac).

Stages become available as you reach them on the selected difficulty, and spell
cards unlock when you encounter them. Undiscovered cards appear as `????????`.
The top screen shows your normal-play captures and attempts, with Custom
Practice attempts excluded from that history.

### Start points

| Start | What you choose |
| --- | --- |
| Beginning | Start at the beginning of the stage. |
| Stage Portion | A part of the stage before or after the midboss, such as `1st Half 2`. |
| Mid Boss | A midboss attack. |
| End Boss | A boss attack. |
| Nonspell | A nonspell attack. |
| Spellcard | A spell card. |
| Frame | A specific frame in the stage. |

### Starting values

| Option | Range |
| --- | --- |
| Lives | 0 to 8 |
| Bombs | 0 to 8 |
| Power | 0 to 128 |
| Score | 0 to 999,999,990 |
| Graze | 0 to 99,999 |
| Point items | 0 to 9,999 |
| Rank | 0 to 32, or up to 99 with Rank Lock |

### Run options

| Option | What it does |
| --- | --- |
| Rank Lock | Holds rank at the chosen value. |
| Repeat Until Stopped | Restarts the section when it ends or you run out of lives. |
| Stop After Section | Ends the run after the selected section. Turn it off to continue through the stage. |
| Skip Dialogue | Skips dialogue during the run. |
| Fake Shot | Uses another shot type's Patchouli attacks in Stage 4. |

## Display

**Split** extends the playfield across both screens. Use **Alignment** to move it up or down. **Quick Info** adds lives and bombs beside the character name.

**Boss Bar** offers the original bar, a horizontal bar with spell decorations and a circular bar around the boss.

## Artwork and sound

**Content** lets you switch between the original artwork and the Retexture Pack, and between original and modern player sprites. **Audio > Sound Set** offers sound effects from Touhou 6, 7, 8 and 11.

## Catch Up

Under **Option > Gameplay**, enable **Catch Up** to run extra simulation steps when frames run late. Leave it off if you prefer the game to slow down during busy scenes.

## Gameplay Bug Fixes

**Option > Gameplay > Gameplay Bug Fixes** defaults to **On**. Set it to **Off** before starting a run to use the original gameplay rules.

Replays recorded with fixes enabled can desync on PC. The 3DS port reads the setting from each recording and automatically turns the fixes off for original PC replays and older recordings without the setting. Playback leaves your saved preference unchanged.

- Screen shake no longer makes enemies disappear at the edges of the playfield.
- Stars from cancelled bullets leave room for regular item drops.
- Timing out Rumia's attack on Easy no longer starts Night Bird.
- Defeating a boss phase on the frame its timer expires no longer skips the next spell.
- Remilia and Flandre stay invulnerable until their final spell introductions finish.
- When a final spell times out during a bomb, Remilia and Flandre return to their normal pose for the defeat sequence.
