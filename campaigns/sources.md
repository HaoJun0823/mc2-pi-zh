# Sources: the user's BattleTech collection

Stage 1 of the campaign pipeline (`planning/future-features/MISSION-AUTHORING.md`).
The books are the user's own copies, kept outside the repo; nothing from
them is committed. Facts are paraphrased and cited by book and page
(`bible.md` files); quotes stay under 15 words.

## How to read them

- **Text PDFs:** `pdftotext -layout` into a scratch folder outside the repo,
  then search. The Era Reports have a text layer.
- **Scanned PDFs** (no text layer): render pages with
  `pdftoppm -f N -l N -r 110 -jpeg` and read the images. Find the pages from
  the book's own table of contents (page 2 or 3) or index; book and PDF
  page numbers match in *The FedCom Civil War*. No OCR tool is installed.
- **Novels (epub):** a zip of XHTML; search the text with a short script.

## The collection (2026-12-01)

| Title | Format | Text | Use |
|---|---|---|---|
| *The FedCom Civil War* (Trossen, Hartford; FanPro 2002), 217 pp. | PDF | scanned | Planet-by-planet history of 3062 to 3067, waves, deployment tables (p. 181 on), atlas, game rules. Thorin pp. 34-35 |
| *Era Report 3062* | PDF | yes | The Inner Sphere at the start of the civil war: factions, units, maps |
| *Era Report 2750* | PDF | yes | Star League era |
| *Era Report 3145* | PDF | yes | Dark Age era |
| *Campaign Operations* | PDF | to check | Campaign rules: contracts, salvage, repair, morale; the economy layer |
| *Mercenary's Handbook 3055* | PDF | to check | Mercenary life, contracts, units |
| *Galtor Campaign* | PDF | to check | A planet-campaign sourcebook (Galtor III), close to a ready campaign outline |
| *Star League* | PDF | to check | Star League era |
| *DropShips and JumpShips* | PDF | to check | Transport; mission set dressing |
| *Experimental Technical Readout: The Clans* | PDF | to check | Clan designs |
| *Age of War* | PDF | to check | Early era |
| *BattleTech Universe Guide* | PDF | to check | Overview of the setting |
| Classic BattleTech novels 1 to 39 | epub | yes | Characters and voice |
| *Measure of a Hero* (Blaine Lee Pardoe), in `Books/` | epub | yes | The novel of the Thorin revolt, Oct 3062 to Feb 3063: the Thorin campaign's detail (added 2026-12-01). Its scene datelines (place, date) map the story; a script lists them and searches by keyword without copying prose |

## Missing for the Thorin campaign

- The later Christifori novels (Odessa and after), for a sequel.
- A *Field Manual* or unit sourcebook with the Fifteenth Arcturan Guards'
  equipment.
