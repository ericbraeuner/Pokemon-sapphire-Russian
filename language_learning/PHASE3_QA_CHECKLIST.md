# Phase 3 emulator QA checklist

Use this checklist with `pokesapphire_learner.gba` after the automated tests and
both builds pass. Test Russian and German separately. Never use the player's real
save or an old emulator save state: copy a `.sav` file to a temporary name, or
start a new disposable save.

## Acceptance rules

- Every listed label and message uses the language selected at new-game setup.
- Live values remain correct: Pokémon, move and item names, quantities, prices,
  levels, stats, money, PP and storage box numbers.
- Text stays inside its window and no glyph is raised, clipped, replaced or
  rendered as an unexpected symbol.
- Menus erase their cursors, borders and highlights when closed.
- Changing language in Settings affects the next covered interaction and survives
  an in-game save and continue.
- Guided/English-help choice affects only the initial tutorial; it never changes
  later gameplay language.

## New game and persistence

- Select Russian, each of A1 and C2, and both English-help choices.
- Repeat with German.
- Verify Birch's introduction, gender/name flow and custom-name heading.
- Set the clock and confirm that its question and Yes/No choices match the selected
  language.
- Save, close the emulator, reopen the ROM and continue. Verify language, level and
  help mode remain selected.
- Open the START menu and select Learning (`Учёба` / `Lernen`). Confirm the
  language, CEFR level, introductory-help setting, exposure count, and dictionary
  count. Use up/down and left/right to change the language and CEFR level.
  Confirm the page redraws in the new language, then save and continue to
  verify the choices persist. Introductory-help history and both counters
  are read-only.

Headless mGBA on `a15268ae0` verified Russian A2 → German B1 and German B1
→ Russian A2 using the Learning page, the in-game save command, and a
reset followed by Continue. In both directions the Continue screen and
reopened Learning page matched the saved language and level. The fixture
had introductory help enabled at new game and kept that history.

On blank saves, headless mGBA also reached custom name entry in all eight
combinations of Russian and German, A1 and C2, and guided and immersion.
Guided mode showed the English control tips before Birch. Immersion skipped
those tips. Birch's dialogue, the gender prompt, and the custom-name heading
used the chosen language. German C2 immersion was also played into the
opening field scene and its three settings were verified after new-game
initialization.

A follow-up emulator pass checked the localized A and B action captions
and cycled through the letter and symbol pages in both languages. The
physical SELECT and START labels still match the controller buttons.

On build `1feb71286`, typing AB, deleting B, and confirming A worked
in both languages. The keyboard and menu highlights cleared on return
to Birch's dialogue. The stock Sapphire rebuild matched its reference
SHA-1 after the naming changes.

The Route 101 fixture loaded through an ordinary map warp on Continue
and started with an empty party. Birch's briefcase, Torchic's selection
prompt, and the opening move text were localized in Russian and German.
Both languages still displayed the stock TORCHIC and POOCHYENA names
in the battle healthboxes and used TORCHIC in the send-out message.

The follow-up build displayed Торчик and Пучиена in Russian and Flemmli
and Fiffyen in German. The send-out and move messages used the localized
starter name. The healthbox borders and gender marks remained visible.
A separate Russian run with the starter nicknamed SPARK retained that
nickname in the healthbox, send-out message, and move text.

On Route 103, mGBA verified the rival's opening dialogue and starter
send-out and the twins' double battle. The battle captions used Тренер
Мэй / Trainer Maike and Близнецы Эми и Лив / Zwil. Nora und Jo. The
German field dialogue now introduces Nora and Jo under the same names.
Plusle and Minun displayed in the selected language in the smaller
healthboxes. The double-battle sentence still uses a singular verb for
the twins and needs a plural form.

## Dialogue dictionary shortcut

- In an authored learning dialogue, wait until a page finishes printing and press
  R. Verify that the dictionary opens in the selected language.
- Close the dictionary. Verify that the exact interrupted page appears again and
  that continuing does not repeat or skip the associated story action.
- Repeat from a multi-page dialogue, from its English Translation screen, and in
  both Russian and German.
- Press R in an ordinary translated textbox that has no curated vocabulary. It
  must retain its normal behavior rather than showing an unrelated dictionary.
- Open the same dictionary from the post-dialogue menu and confirm that it still
  returns to that menu cleanly.
- Obtain or find an item, use an item, and trigger a shop/Bag message covered by
  `field_dictionary.json`. Press R and verify its glossary, replayed live item
  name or quantity, and subsequent event behavior.

## 2026-11-25 Continue and learner dialogue smoke check

A German in-game save opened on the Continue screen in mGBA 0.10.5.
`Name`, `Zeit`, the seven-character name, and the `0:23` play time fit
without clipping or colliding. After continuing into Littleroot, the Learning
screen showed A1 and accepted a change to A2. The lab assistant's dialogue
replayed from its first page when selecting `Noch einmal`, and `Wörterbuch`
showed the expected definition for `erforschen`.

Changing the test save to Russian took effect in the same conversation. A
normal save followed by an emulator restart preserved Russian, and the Russian
Continue labels fit alongside the same name and the updated play time.

The same interaction reproduced a shortcut gap after the final page finished
printing. The dialogue was already waiting for A or B, after the field text
printer stopped listening for R. In the rebuilt ROM, pressing R after the lab
sign finished opened the correct glossary in Russian and German. Pressing R
again left the Russian glossary open, and closing it restored the exact sign
text. The German glossary included the article in `der Professor`.
The shortcut also opened the glossary from the German sign's English
translation and from the last page of the lab assistant's multi-page dialogue.
Closing the latter glossary restored the final `nahe.` page. After a normal
save and reset in the repaired build, Learning still showed German and A2.

## 2026-11-25 START menu and Trainer Card

The Russian START menu now uses `Декс` inside the existing cursor and window.
The Continue screen and Trainer Card still show the full Russian Pokédex label.
The Trainer Card front and back title were checked in Russian and German with
a seven-character name, a five-digit ID, cash, a Pokédex count and play time.
The badge heading clears the numbered slots in both languages. A disposable
RAM fixture filled the first and last slots, which both stayed clear of the
labels in Russian and German. That fixture also populated all six rows on the
back of the player's card. The Hall of Fame time (3:33:50), four-digit Link
Battle and Battle Tower figures, five-digit trade and Pokéblock counts, and
three-digit contest count displayed without collisions in either language.
The Pokéblock row still uses the game's small Pokéblock logo in both languages.
The test above covered locally populated records.

In mGBA 0.10.5 local multiplayer, separate Russian and German learner saves
joined the Oldale Trade Center and displayed both players in the trade room.
The Russian player faced the German player and got the localized prompt with
the correct remote name. Acknowledging the prompt produced a link error on
both consoles before the remote card could be checked. The error screen was
in English. Under the same emulator setup and with copies of the same saves,
the checksum-matching stock Sapphire build opened the remote card in both
directions with the expected names and trainer IDs.

The pre-layout learner build reproduced the same disconnect. Its emulator
trace reached the Trainer Card's regular drawing callback and then recorded a
full receive queue and a checksum error. The Trainer Card prints its
formatted play time every frame. The learner lookup now skips formatted RAM
strings because the lookup tables only contain ROM addresses.

With that guard, the Russian and German players each opened the other card
using the normal Trade Center interaction. Their prompts and card labels
used the viewing player's language, and the remote names and IDs matched
both test saves. Both players returned to the same trade room after closing
the cards. A second run used the German player as host, showed the two-player
count and confirmation together, and opened both populated remote card backs.
The received record values matched the fixtures and fit on both screens.
A checksum failure injected into the disposable connection displayed the
error and recovery instructions in the local language on both consoles.
The preset Easy Chat phrase and the linked card's color name were still in
English.
The same linked pair could take the two seats and enter the Pokémon selection
screen in both languages. The Russian connection notice immediately before it
spilled out of its small box, as did the German wait notice during
cancellation. The Russian player declined the cancellation prompt and
returned to the selection screen. Both players then confirmed cancellation
and returned to the trade room with the link still active. A completed
Pokémon trade was then verified with disposable saves. Each side selected a
distinct nickname, confirmed in the trade interface, received the other's
Pokémon, and returned to the selection screen. Reading the resulting saves
confirmed the exchanged nicknames and one extra trade on each side.

The rebuilt trade UI was checked with a second complete swap. The connection
and wait notices used dark text on the light background and fit their boxes.
Both consoles showed the confirmation prompt and the Pokémon's moves in the
viewer's language, then saved the received Pokémon. Both cancelled a
follow-up trade and returned to the trade room. Each player also saw the
localized copper card color when interacting with the other player. The
linked card's Easy Chat greeting remains English.

## Party and summary

- Open each party action, including summary, switch, item, mail and cancel.
- View summary pages for a normal Pokémon and an Egg.
- Check stats, nature, ability and description, held item, experience, move names,
  type/PP labels, encounter location, ribbons and all page headings.
- Exercise give, take and swap held-item flows, including an already-held item.
- Test move learning, replacing a move, refusing, HM refusal and the animated
  forgetting sequence.

## Bag and item effects

- Open every pocket and switch pockets in both directions.
- Exercise use, give, toss, register, deselect, check and cancel.
- Test healing HP, status and confusion; restoring PP; stat medicine; Rare Candy;
  Repel; Escape Rope; TM/HM; Coin Case; and a field-use failure.
- Obtain, find, buy, sell, deposit and withdraw items. Confirm the actual name,
  quantity and price appear in every message.

## Pokédex

- Check an unseen entry and a seen/caught entry.
- Exercise list navigation, alphabetical mode, color/type filters, sort modes,
  search results, area, cry, size comparison and return/cancel paths.
- Inspect several Hoenn species descriptions in each language for page overflow.

## 2026-09-23 Pokédex list smoke check

Copied early-game saves opened the Pokédex list in both languages. The Russian
and German seen/caught counters, menu command, numbered list rows, and caught
Torchic entry rendered in the selected language without an overflow. This is a
list-screen check only: unseen detail pages, filters, ordering, search, area,
cry, size, and most species descriptions remain unverified. Selecting the
caught Torchic row also showed its localized category, height, weight, page
caption, and first description page in both languages without clipping. Its
other detail pages and all other species remain unverified.

Selecting Torchic's Area control exposed the stock `AREA UNKNOWN` sign for its
unavailable encounter data. The learner build now replaces that animated sign
with `НЕИЗВ.` / `UNBEK.` while retaining its original border and three-sprite
layout. The repaired sign was checked in the emulator in both languages. Area
maps with known encounter locations remain unverified.

Torchic's Cry control opened in both languages with its localized navigation
label and cry caption. Its Size control initially exposed the English dynamic
caption `SIZE COMPARED TO` because it appends the player's name after rendering.
The caption now uses the selected language (`Размер рядом с` / `Größe neben`),
and both rebuilt Size screens were checked in the emulator. Cry playback,
known-area maps, and size behavior for other species remain unverified.

The Select-button search screen was opened in both languages. Its Name, Color,
Type, Sort, View, Search, and back controls, along with the default filter
values and explanatory line, rendered without overflow. Executing a search and
checking alternative sort/filter values and cancellation remain unverified.

The default search was then executed in both languages. The translated
`searching` and `complete` notices displayed before the result list opened with
localized species names, counters, and its menu label. Alternative filter/sort
values, empty results, and cancellation remain unverified.

## Shop, storage and save/options

- Buy and sell one item and several items; test insufficient money, no bag room and
  a full shop-delivery flow. Confirm the Russian `ДЕНЬГИ` or German `GELD` sprite.
- Open Pokémon storage; exercise deposit, withdraw, move, summary, mark, name,
  release, jump, wallpaper, party, close box and cancellation/warning paths.
- Visit Options and change every setting. Verify every heading and choice, including
  text speed, battle scene/style, sound, buttons and frame.
- Save normally and test overwrite, save success and save-error text where a safe
  emulator fixture permits it.

## Battle shared flows

- Run wild, trainer, rival and double battles.
- Test send out, withdraw, switch, status, weather, stat changes, move failure,
  catching, nickname prompt, Pokédex registration, party-full PC transfer, defeat,
  victory and fleeing.
- Trigger an evolution, then test completion and cancellation.

Record each problem with language, screen, exact preceding action, screenshot and
whether it reproduces after reopening the ROM. A Phase 3 emulator pass is complete
only when every section above passes in Russian and German or has a tracked defect.

## 2026-09-16 targeted PC check

Using copied early-game saves and a separate ROM in `build/phase3-item-qa/`, mGBA
was driven normally from Littleroot Town through Mom's event to the player's
upstairs PC. In Russian and German, the PC opening message, main PC menu, item
storage menu, and stored Potion list rendered in the selected language. The
withdraw quantity prompt preserved the live item name and quantity of one in
both languages (`Зелье / Взять: 1.` and `Trank / Geholt: 1.`). Depositing one
Potion from the Bag likewise displayed the correct name and quantity in both
languages. The Russian deposit question was corrected from the ambiguous
`Сколько оставить?` to `Сколько положить?` and rechecked in mGBA. The captured
screens fit their windows and showed no visibly misplaced glyphs. This checks
only this one item and route; other PC branches remain unverified. These
emulator files are ignored test artifacts, not release files.

## 2026-09-16 PC quantity and cancellation follow-up

From copied Russian and German saves, depositing two Potions displayed quantity
two in the selector and the completed message (`В ПК: 2.` / `Im PC: 2.`).
Cancelling the deposit quantity prompt with B returned to the Bag with the
original stack of two still present. A second B returned to the translated PC
item-storage menu, with no lingering text box or cursor. Reopening the PC
showed a stack of two; withdrawing both rendered the selected quantity and
result message (`Взято: 2.` / `Geholt: 2.`). Cancelling the withdrawal quantity
prompt instead kept the stack of two in the PC and returned cleanly to the
translated item-storage menu. Other PC branches and storage capacity limits
remain unverified.

## 2026-09-17 Oldale mart check

Using copied early-game saves, mGBA traversed Route 101 into the Oldale mart
in both languages. A temporary Repel counter was set only in emulator RAM to
keep wild battles from interrupting the shop fixture. The clerk's greeting,
Buy/Sell/Exit menu, item list, quantity prompt, confirmation, and thank-you
message rendered in the selected language. Buying two Poke Balls showed a
total of 400 and changed the displayed money from 1050 to 650. Selling one
Potion showed a price of 150 and raised the displayed money to 800. B at each
quantity prompt returned to the preceding list, and another B returned to
the clerk menu without leaving a cursor or text box behind. In a separate
copied run, buying five Poke Balls left 50; choosing a 300-cost Potion showed
the translated insufficient-money message in both languages. The screens
fit their windows, with no visibly misplaced glyphs.

## 2026-09-17 Oldale mart quantity and capacity follow-up

Buying two Potions created a Bag stack of three. Selling two then showed a
total of 300, left one Potion in the Bag, and raised displayed money from 450
to 750 in both languages. For the no-room branch, a disposable emulator
fixture filled all 20 item-pocket slots in RAM with distinct items before a
Potion purchase. Russian showed `В сумке нет места!`; German showed `Kein Platz
im Beutel!`. The purchase was refused and the displayed money remained 1050.
No saved game or released ROM was modified by that fixture. Shop variants
outside Oldale remain unverified.

## 2026-09-17 Options and save persistence check

In both languages, the Options screen responded to changes in text speed,
battle animation, battle style, sound, button mode, and frame style. The
headings and choices fit their windows, and closing Options left no stray
border or highlight. Disposable copied saves were given Russian/C2/immersion
or German/A1/guided learner variables in emulator RAM, then saved through the
normal in-game Save menu. The save and overwrite prompts displayed in the
selected language. After closing and reopening the ROM with copies of those
new saves, the three learner values were respectively `1,6,2` and `2,1,1`,
and the changed Options choices still appeared selected. This verifies
persistence through Save/Continue; it does not by itself verify the new-game
setup selections, every frame theme, or a save-error path.

## 2026-09-17 Summary type-badge check

The learner build now substitutes Russian and German lettering in the shared
32×16 type/category icon sheet used by Pokémon Summary. Automated checks confirm
the 23-icon order and byte size, preserve each source border and the mystery
icon, and reject labels that exceed the icon interior. A rebuilt ROM was opened
in mGBA with disposable copied Russian and German saves. The Fire badge on the
Pokémon page and Normal badges on the move page rendered in the selected
language, including the full German `NORMAL` label. Summary page navigation and
return still worked. Other type/category badges have not each been exercised
in the emulator, and other Summary text remains part of the Phase 3 checklist.

## 2026-09-17 Party item handoff check

From a disposable copied German save, the Party action menu opened the translated
Item submenu (`GEBEN`, `NEHMEN`, `Zurück`). Choosing Give opened the Bag with the
correct Potion (`Trank`) and translated description. This exposed the remaining
English pocket graphic `Items`. Its shared German Bag label is now `Sachen`;
the rebuilt ROM showed `Sachen` in the same Give-item flow, and cancelling the
Bag returned cleanly to the Party action menu. Follow-up disposable runs in
both languages gave the Potion to the party Pokémon, then took it back. The
give/take messages used the live item and Pokémon names; the held-item marker
appeared after Give and cleared after Take. The action menu returned without a
stray border. The copied test Pokémon has an artificial `FFFFFFFF` nickname.
Other party/item edge cases remain unverified.

## 2026-09-17 Held-item swap and refusal check

In separate disposable Russian and German emulator runs, an Antidote was added
to the Bag in RAM alongside the saved Potion; the source saves were not edited.
After giving the Potion, selecting the Antidote showed the existing held item,
the localized Yes/No swap question, and the replacement message. Taking the
held item afterward returned Antidote (`Противоядие` / `Gegengift`), confirming
the accepted swap changed the held item. In separate runs, choosing No returned
to the Party menu without a stray border; taking the held item then returned
Potion (`Зелье` / `Trank`), confirming the refusal preserved the old item. These
runs do not cover a full Bag, a mail item, or other party edge cases.

## 2026-09-17 Bag Potion effect check

Using separate copied saves in mGBA, the Bag's Potion action menu and party
target prompt appeared in Russian and German. With the Pokémon already at full
HP, Use displayed `Это не подействует.` / `Das hat keine Wirkung.` and returned
to the Bag with the Potion quantity unchanged. In separate disposable runs,
only the Pokémon's current HP was lowered from 23 to 3 in emulator RAM. Using
the Potion restored 20 HP, showed the localized result with the live Pokémon
name, and returned to the Bag with the Potion consumed. The original saves and
released ROM were not modified by these fixtures. Other item effects remain
unverified.

## 2026-09-17 Bag Toss check

With copied Russian and German saves, Toss opened the translated quantity and
Yes/No prompts for one Potion. Choosing Yes displayed the live item name and
quantity; the completed Bag then contained only Close, confirming the Potion
was removed. The completion wording was clarified to `Выброшено: 1.` and
`Entsorgt 1.` and rechecked in the rebuilt learner ROM. Separate No runs
returned to the Bag with the Potion still present. The copied source saves
were unchanged. In additional disposable runs, a three-Potion stack was placed
in emulator RAM; selecting quantity two displayed `2` in the confirmation and
completion messages, then left exactly one Potion in the Bag in both languages.
Other pockets and capacity limits remain unverified for Toss.

## 2026-09-17 Bag pocket navigation check

Using copied saves, mGBA cycled through all five Bag pockets in both directions
in Russian and German, including wrapping from the last pocket to the first.
The shared graphic labels rendered as `Предметы`, `Покеболы`, `ТМ и НМ`,
`Ягоды`, `Важное` and `Sachen`, `Bälle`, `TM und VM`, `Beeren`, `Basis`.
The populated item and Poké Ball pockets retained their translated names and
descriptions. Empty pockets showed only the translated Close entry, and no
stray cursor or border remained after switching. This does not exercise item
actions within the empty pockets or their behavior when populated.

## 2026-09-17 Poké Ball pocket action check

In both languages, the populated Poké Ball pocket showed five balls and a
translated description. Its field Bag action menu offered Give, Toss, and
Back, without a Use action. Choosing Give opened the translated party target
prompt and displayed the live Poké Ball and Pokémon names in the result. The
disposable runs do not verify throwing a ball in battle, or other ball types.

## 2026-09-17 Escape Rope field-use failure check

An Escape Rope was added only to disposable emulator RAM in the item pocket.
Outside a cave, using it displayed the translated advice (`Совет папы: всему
своё время и место!` / `Papas Rat: Nicht jetzt, nicht hier!`). Closing the
message returned to the Bag with the Rope still at quantity one in both
languages and no leftover window. This checks a field-use failure only; using
Escape Rope successfully inside a cave remains unverified.

## 2026-09-17 Antidote and shared status-badge check

An Antidote and ordinary poison status were added only in disposable emulator
RAM. The Russian and German Party screens showed localized poison badges
(`ЯД` / `GIF`). Using the Antidote displayed the translated cure message,
cleared poison, and consumed the Antidote. The rebuilt Summary screen also
showed the localized poison badge on its pages. Automated checks preserve the
seven-badge tile layout and outer pixels; an enlarged preview was inspected to
confirm that every generated badge has visible lettering. Separate copied-save
emulator runs also displayed sleep, paralysis, burn, and freeze in both Party
and Summary, in both languages. Their labels were legible and aligned within
the original badge borders. These runs injected a status value in emulator RAM;
they do not test acquiring or curing those conditions in normal gameplay.
Faint and Pokérus remain source/preview checked only, and enemy battle
health-box badges remain unverified.

In separate copied Russian and German runs, using Antidote on the same healthy
Pokémon displayed `Это не подействует.` / `Das hat keine Wirkung.` and returned
to the Bag with the Antidote still at quantity one. The unsuccessful use did
not leave a Party window or consume the item.

Copied-save runs also added a Paralyze Heal and ordinary paralysis only in
emulator RAM. Selecting the item, choosing the party member, and closing the
result displayed the localized cure message (`Паралич снят.` / `Paralyse
geheilt.`). The paralysis badge cleared, and reopening the Bag showed the
remaining Potion but no Paralyze Heal, confirming that the successful treatment
was consumed. The same full Bag flow passed for Burn Heal, Ice Heal, and
Awakening in both languages: their results read `Ожог вылечен.` / `Brand
geheilt.`, `разморожен.` / `aufgetaut.`, and `просыпается.` / `wacht auf.`
after the live player name. In each case the status cleared and the cure item
was consumed while the original Potion remained. Full Heal likewise cleared
ordinary burn in both copied-save runs, showed `снова здоров.` / `wieder
gesund.`, and was consumed. This completes the ordinary Bag status-cure paths;
natural battle infliction and cure flows remain unverified.

## 2026-09-17 Battle health-box poison badge check

The five battle health-box status badges now use a learner-only tile range,
separate from the Party/Summary sheet. A test verifies that the original five
badges occupy exactly tile indices 0x15–0x23 in the stock health-box table and
that the generated replacements preserve their outer pixels and tile count.
From copied early-game saves, a Pokémon was poisoned only in emulator RAM and
entered a wild battle through Route 101. The player's health box showed `ЯД`
in Russian and `GIF` in German, while the HP bar and other health-box graphics
still rendered. Further copied-save runs injected sleep, paralysis, burn, and
freeze in emulator RAM and reached live wild battles in both languages. Each
player health-box badge (`СОН`, `ПАР`, `ОЖГ`, `ЛЁД` / `SCH`, `PAR`, `VER`, `EIS`)
was visibly lettered within its original border, with the HP bar intact. The
first route script sometimes stopped in tall grass without triggering combat;
the remaining cases were checked after a revised walking loop actually entered
battle. A separate wild-battle run set poison only in emulator RAM for the
opponent and showed `ЯД` in Russian and `GIF` in German in the enemy health
box. The learner hook now covers each of the four engine health-box tile ranges,
including the two used by double battles, but enemy sleep/paralysis/burn/freeze
and double-battle rendering remain unverified. These runs do not prove natural
infliction/cure flows.

## Link Trainer Card greetings

Trainer Cards now show the default greeting in the viewer's selected language.
Custom greetings retain their existing word IDs. German has 993 general word
labels, while Russian has 61 words covering the greeting and trainer groups.
The card also uses localized move and species names where available.

In a live two-player mGBA link session, the German viewer saw the custom greeting
with German words, and the Russian viewer saw the default greeting in Russian.
Switching that disposable viewer to German also showed the German default.
Both cards closed and returned to the link room. Broader Russian vocabulary and
the Easy Chat editor remain to be localized and checked.

The Easy Chat editor uses the translated category headings and looks up each
visible word by its existing ID. A label must fit the 72-pixel word column and
its text buffer. Missing or oversized labels use the original word. The
editable phrase cells and the compact preview now share that lookup with
their own layout limits. The compact preview uses the original row if the
translated words and spaces would overflow. The letter index groups fitting
translations by their displayed first letter. German umlauts share the base
letter key and the Russian keyboard combines some neighboring letters to fit
the grid. Words keep their original relative order within each group.
Russian entries that still display English are accessible through their
categories.

In mGBA, a disposable ROM copy routed an Oldale Center clerk to the normal
profile editor. The Russian letter grid and its cursor rendered, and selecting
А showed Russian entries including АХАХА and АТАКА. Selecting АХАХА changed
the first word in the profile, and cancelling returned to the center. Changing
the disposable session's language in RAM and reopening the editor showed the
German letter grid and MEHR. Selecting A showed German entries including
ABWESEND and AKZEPTIEREN. Choosing ABWESEND updated the first word in the
profile. The profile heading, help text, and several button labels still
appeared in English. This check did not write an in-game save.

The Russian species-name fixture used a copied save with National Pokédex
access and Bulbasaur's seen and caught flags set in RAM. Easy Chat displayed
БУЛЬБАЗАВР and НИДОРАН♀, including the female symbol. The Pokédex list exposed
a separate limit that counted font-control bytes as letters. The renderer
now measures the full name in pixels and shortens names that exceed the
list column. The follow-up mGBA run loaded a disposable National Pokédex
save into a9db5597e. БУЛЬБАЗАВР appeared in full in the list, on the entry
page, and on the cry screen. Bulbasaur's classification, measurements, and
entry prose still appeared in English. The run did not modify a player save.

The subsequent source update adds Russian and German for the dynamic editor
headings, help lines, and confirmation prompts. The generated strings fit
their configured widths, including prompts that join two strings on one line.
An mGBA run using a disposable copy verified the Russian ПРОФИЛЬ heading,
both Russian help lines, and the Russian quit prompt with Да and Нет. The
same session showed the German PROFIL heading and both German help lines
after switching its language in RAM and reopening the editor.
The following source update localizes the Easy Chat action labels and mode
indicator graphics. The output preserves palette indices and pixels outside
the label rectangles, and uses the same tile counts as the original assets.
The physical SELECT and B button markings remain recognizable.

With the graphics loaded in mGBA, the editor showed Russian category and
letter mode badges and the German A–Z badge and action row. The white side
labels were hard to read against the light panel, so the generator now
restores the stock shadow color under the localized lettering.
The clean build for d8a194401 matched the contrast preview byte for byte.
In mGBA, both languages displayed the shadowed side labels and mode badge
in letter mode. Russian showed РЕЖ., УДАЛ., and НАЗАД. German showed MOD.,
LÖSCH., and ZURÜCK. The labels stayed within the panel.

The next source update shortens translated labels with an ellipsis in
fixed-width picker and phrase cells. The original word ID and the full
translation used on the Trainer Card are preserved. The letter index
includes these shortened labels under their translated initials. In mGBA,
the right profile cell initially hid the ellipsis behind the frame. Capping
the text at the frame's inner border displayed ДОБРО ПОЖА… in that cell.
In the Russian letter picker, М showed МЯГКАЯ ИГРУ… and selecting it stored
the original Hobbies word ID 0x1A24 in the editor. This used a disposable
save and a test script that opens the normal profile editor. In the same
fixture, the German PLÜSCHPUPPEN fit in full in the right profile cell and
under P in the picker. Selecting it also preserved word ID 0x1A24.

On the optimized build, mGBA's frame callback counted 37 frames for Russian
and 46 for German from entering the editor callback to enabling the editor's
display. These timings use an Oldale clerk routed to the profile editor in a
disposable ROM. They exclude the preceding field fade and do not measure a
before-and-after speedup.
## Kanto starter descriptions and metric measurements

In mGBA, both Russian Bulbasaur description pages displayed with СТР 1
and СТР 2 and measurements of 0,7 м and 6,9 кг. German page 1 showed
Bisasam and measurements of 0,7 m and 6,9 kg. The revised tilemap cleared
the original HT and WT labels in both languages. Recheck the German badge
period and the spacing between Russian labels and values after the layout
adjustment.

## National Pokédex coverage

Build `a38a49195` links Russian and German categories and both page strings
for all 386 National Pokédex numbers. The source and linker-map audit checked
each species' actual category and description switch cases, verified the six
referenced translation symbols, and checked that a name is available in both
languages for each species. The stock Sapphire rebuild also matched
`sapphire.sha1`.

On a disposable National Pokédex save, review several entries from both new
regions, including a gendered Nidoran, a species with a long name or category,
and a species with a three-digit weight. Check both pages in both languages
and confirm that turning the page and returning to the list preserve the
selected entry.

Headless mGBA spot check on `a38a49195` used a disposable copy of the
National Pokédex save and added seen/caught flags only in emulator memory.
Bulbasaur displayed both Russian pages. Nidoran♀ displayed both pages in
Russian and German, retained its gender mark, and reopened at the same
list entry after switching languages. German Onix displayed 210,0 kg
and German Tyranitar displayed 202,0 kg. The values had visible spacing
and stayed within the panel. The German period sat on the baseline on
both page badges.
