#include "global.h"
#include "learner.h"
#if LEARNER_DEMO
#define DexLearnerText Learner_Translate
#else
#define DexLearnerText(text) (text)
#endif
#include "gba/m4a_internal.h"
#include "pokedex.h"
#include "battle.h"
#include "data2.h"
#include "decompress.h"
#include "event_data.h"
#include "graphics.h"
#include "m4a.h"
#include "main.h"
#include "menu.h"
#include "menu_cursor.h"
#include "palette.h"
#include "pokedex_area_screen.h"
#include "pokedex_cry_screen.h"
#include "pokemon.h"
#include "random.h"
#include "overworld.h"
#include "constants/songs.h"
#include "sound.h"
#include "constants/species.h"
#include "string_util.h"
#include "strings.h"
#include "task.h"
#include "trig.h"
#include "scanline_effect.h"
#include "ewram.h"

struct PokedexListItem
{
    u16 dexNum;
    u16 seen:1;
    u16 owned:1;
};

struct PokedexView
{
    struct PokedexListItem pokedexList[NATIONAL_DEX_COUNT + 1];
    u16 pokemonListCount;
    u16 selectedPokemon;
    u16 selectedPokemonBackup;
    u16 dexMode;
    u16 dexModeBackup;
    u16 dexOrder;
    u16 dexOrderBackup;
    u16 seenCount;
    u16 ownCount;
    u16 monSpriteIds[4];
    u16 selectedMonSpriteId;
    s16 pokeBallRotationStep;
    s16 pokeBallRotationBackup;
    u8 pokeBallRotation;
    u8 initialVOffset;
    u8 scrollTimer;
    u8 scrollDirection;
    s16 listVOffset;
    s16 listMovingVOffset;
    s16 scrollMonIncrement;
    s16 maxScrollTimer;
    u16 scrollSpeed;
    u16 unk63A[4]; // Cleared, never read
    u8 unk642[8];
    u8 currentPage;
    u8 currentPageBackup;
    u8 isSearchResults:1;
    u8 selectedScreen;
    u8 descriptionPageNum;
    u8 screenSwitchState;
    u8 menuIsOpen;
    u16 menuCursorPos;
    s16 menuY;     //Menu Y position (inverted because we use REG_BG0VOFS for this)
    u8 unk656[8]; // Cleared, never read
    u8 unk65E[8]; // Cleared, never read
};

enum
{
    DEX_MODE_HOENN,
    DEX_MODE_NATIONAL
};

enum
{
    PAGE_SCREEN,
    AREA_SCREEN,
    CRY_SCREEN,
    SIZE_SCREEN
};

struct SearchOptionText
{
    const u8 *description;
    const u8 *title;
};

struct SearchOption
{
    const struct SearchOptionText *texts;
    u8 taskDataCursorPos;
    u8 taskDataScrollOffset;
    u16 numOptions;
};

struct SearchMenuTopBarItem
{
    const u8 *text;
    u8 highlightX;
    u8 highlightY;
    u8 highlightWidth;
};

struct SearchMenuItem
{
    const u8 *text;
    u8 titleBgX;
    u8 titleBgY;
    u8 titleBgWidth;
    u8 selectionBgX;
    u8 selectionBgY;
    u8 selectionBgWidth;
};

extern struct MusicPlayerInfo gMPlayInfo_BGM;
extern u8 gReservedSpritePaletteCount;
extern struct SpriteTemplate gCreatingSpriteTemplate;
extern u8 gDexCryScreenState;
extern const u8 gPokedexMenu_Gfx[];
extern const u8 gUnknown_08E96738[];
extern const u8 gPokedexStartMenuMain_Tilemap[];
extern const u8 gPokedexStartMenuSearchResults_Tilemap[];
extern const u8 gUnknown_08E9C6DC[];
extern const u8 gUnknown_08E96BD4[];
extern const u8 gPokedexScreenSelectBarMain_Tilemap[];
extern const u8 gPokedexScreenSelectBarSubmenu_Tilemap[];
extern const u16 gPokedexMenu_Pal[];
extern const u16 gPokedexMenu2_Pal[];
extern const struct CompressedSpriteSheet gTrainerFrontPicTable[];
extern const struct MonCoords gTrainerFrontPicCoords[];
extern const struct PokedexEntry gPokedexEntries[];
extern const u8 gPokedexMenuSearch_Gfx[];
extern const u8 gPokedexMenuSearch_Tilemap[];
extern const u16 gPokedexMenuSearch_Pal[];
extern const u8 gTypeNames[][7];
extern const u8 gPokedexMenu2_Gfx[];

static EWRAM_DATA struct PokedexView *gPokedexView = NULL;
static EWRAM_DATA u16 sLastSelectedPokemon = 0;
static EWRAM_DATA u8 sPokeBallRotation = 0;
static EWRAM_DATA struct PokedexListItem *sPokedexListItem = NULL;

u8 gUnusedPokedexU8;
IntrCallback gPokedexVBlankCB;

static u8 LoadSearchMenu(void);

static const u16 sPokedexSearchPalette[] = INCBIN_U16("graphics/pokedex/search.gbapal");
static const u16 sNationalPokedexPalette[] = INCBIN_U16("graphics/pokedex/national.gbapal");
const u8 gEmptySpacce_839F7FC[0xA4] = {0};
static const u8 gUnknown_0839F8A0[] = INCBIN_U8("graphics/pokedex/pokedex_cry_layout.bin.lz");
static const u8 gUnknown_0839F988[] = INCBIN_U8("graphics/pokedex/pokedex_size_layout.bin.lz");
#if ENGLISH
static const u8 gUnknown_0839FA7C[] = INCBIN_U8("graphics/pokedex/noball.4bpp.lz");
#elif GERMAN
extern const u8 gUnknown_0839FA7C[];
#endif

#include "data/pokedex_orders.h"
static const struct OamData gOamData_83A0404 =
{
    .y = 160,
    .affineMode = 0,
    .objMode = 0,
    .mosaic = 0,
    .bpp = 0,
    .shape = 0,
    .x = 0,
    .matrixNum = 0,
    .size = 0,
    .tileNum = 0,
    .priority = 1,
    .paletteNum = 0,
    .affineParam = 0,
};
static const struct OamData gOamData_83A040C =
{
    .y = 160,
    .affineMode = 0,
    .objMode = 0,
    .mosaic = 0,
    .bpp = 0,
    .shape = 1,
    .x = 0,
    .matrixNum = 0,
    .size = 0,
    .tileNum = 0,
    .priority = 0,
    .paletteNum = 0,
    .affineParam = 0,
};
static const struct OamData gOamData_83A0414 =
{
    .y = 160,
    .affineMode = 0,
    .objMode = 0,
    .mosaic = 0,
    .bpp = 0,
    .shape = 1,
    .x = 0,
    .matrixNum = 0,
    .size = 3,
    .tileNum = 0,
    .priority = 0,
    .paletteNum = 0,
    .affineParam = 0,
};
static const struct OamData gOamData_83A041C =
{
    .y = 160,
    .affineMode = 0,
    .objMode = 2,
    .mosaic = 0,
    .bpp = 0,
    .shape = 0,
    .x = 0,
    .matrixNum = 0,
    .size = 2,
    .tileNum = 0,
    .priority = 1,
    .paletteNum = 0,
    .affineParam = 0,
};
static const struct OamData gOamData_83A0424 =
{
    .y = 160,
    .affineMode = 0,
    .objMode = 0,
    .mosaic = 0,
    .bpp = 0,
    .shape = 1,
    .x = 0,
    .matrixNum = 0,
    .size = 3,
    .tileNum = 0,
    .priority = 0,
    .paletteNum = 0,
    .affineParam = 0,
};
static const struct OamData gOamData_83A042C =
{
    .y = 160,
    .affineMode = 0,
    .objMode = 0,
    .mosaic = 0,
    .bpp = 0,
    .shape = 2,
    .x = 0,
    .matrixNum = 0,
    .size = 0,
    .tileNum = 0,
    .priority = 0,
    .paletteNum = 0,
    .affineParam = 0,
};
static const union AnimCmd gSpriteAnim_83A0434[] =
{
    ANIMCMD_FRAME(3, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A043C[] =
{
    ANIMCMD_FRAME(1, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A0444[] =
{
    ANIMCMD_FRAME(16, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A044C[] =
{
    ANIMCMD_FRAME(32, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A0454[] =
{
    ANIMCMD_FRAME(64, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A045C[] =
{
    ANIMCMD_FRAME(96, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A0464[] =
{
    ANIMCMD_FRAME(128, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A046C[] =
{
    ANIMCMD_FRAME(160, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A0474[] =
{
    ANIMCMD_FRAME(192, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A047C[] =
{
    ANIMCMD_FRAME(224, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A0484[] =
{
    ANIMCMD_FRAME(226, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A048C[] =
{
    ANIMCMD_FRAME(228, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A0494[] =
{
    ANIMCMD_FRAME(230, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A049C[] =
{
    ANIMCMD_FRAME(232, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A04A4[] =
{
    ANIMCMD_FRAME(234, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A04AC[] =
{
    ANIMCMD_FRAME(236, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A04B4[] =
{
    ANIMCMD_FRAME(238, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A04BC[] =
{
    ANIMCMD_FRAME(240, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A04C4[] =
{
    ANIMCMD_FRAME(242, 30),
    ANIMCMD_END,
};
static const union AnimCmd gSpriteAnim_83A04CC[] =
{
    ANIMCMD_FRAME(4, 30),
    ANIMCMD_END,
};
static const union AnimCmd *const gSpriteAnimTable_83A04D4[] =
{
    gSpriteAnim_83A0434,
};
static const union AnimCmd *const gSpriteAnimTable_83A04D8[] =
{
    gSpriteAnim_83A043C,
};
static const union AnimCmd *const gSpriteAnimTable_83A04DC[] =
{
    gSpriteAnim_83A0444,
};
static const union AnimCmd *const gSpriteAnimTable_83A04E0[] =
{
    gSpriteAnim_83A044C,
    gSpriteAnim_83A0454,
    gSpriteAnim_83A045C,
    gSpriteAnim_83A0464,
};
static const union AnimCmd *const gSpriteAnimTable_83A04F0[] =
{
    gSpriteAnim_83A046C,
    gSpriteAnim_83A0474,
};
static const union AnimCmd *const gSpriteAnimTable_83A04F8[] =
{
    gSpriteAnim_83A047C,
    gSpriteAnim_83A0484,
    gSpriteAnim_83A048C,
    gSpriteAnim_83A0494,
    gSpriteAnim_83A049C,
    gSpriteAnim_83A04A4,
    gSpriteAnim_83A04AC,
    gSpriteAnim_83A04B4,
    gSpriteAnim_83A04BC,
    gSpriteAnim_83A04C4,
};
static const union AnimCmd *const gSpriteAnimTable_83A0520[] =
{
    gSpriteAnim_83A04CC,
};
static void SpriteCB_Scrollbar(struct Sprite *);
static const struct SpriteTemplate gSpriteTemplate_83A0524 =
{
    .tileTag = 4096,
    .paletteTag = 4096,
    .oam = &gOamData_83A0404,
    .anims = gSpriteAnimTable_83A04D4,
    .images = NULL,
    .affineAnims = gDummySpriteAffineAnimTable,
    .callback = SpriteCB_Scrollbar,
};
static void SpriteCB_ScrollArrow(struct Sprite *);
static const struct SpriteTemplate sScrollArrowSpriteTemplate =
{
    .tileTag = 4096,
    .paletteTag = 4096,
    .oam = &gOamData_83A040C,
    .anims = gSpriteAnimTable_83A04D8,
    .images = NULL,
    .affineAnims = gDummySpriteAffineAnimTable,
    .callback = SpriteCB_ScrollArrow,
};
static void SpriteCB_DexListInterfaceText(struct Sprite *);
static const struct SpriteTemplate gSpriteTemplate_83A0554 =
{
    .tileTag = 4096,
    .paletteTag = 4096,
    .oam = &gOamData_83A0414,
    .anims = gSpriteAnimTable_83A04E0,
    .images = NULL,
    .affineAnims = gDummySpriteAffineAnimTable,
    .callback = SpriteCB_DexListInterfaceText,
};
static void SpriteCB_RotatingPokeBall(struct Sprite *);
static const struct SpriteTemplate gSpriteTemplate_83A056C =
{
    .tileTag = 4096,
    .paletteTag = 4096,
    .oam = &gOamData_83A041C,
    .anims = gSpriteAnimTable_83A04DC,
    .images = NULL,
    .affineAnims = gDummySpriteAffineAnimTable,
    .callback = SpriteCB_RotatingPokeBall,
};
static void SpriteCB_SeenOwnInfo(struct Sprite *);
static const struct SpriteTemplate gSpriteTemplate_83A0584 =
{
    .tileTag = 4096,
    .paletteTag = 4096,
    .oam = &gOamData_83A0424,
    .anims = gSpriteAnimTable_83A04F0,
    .images = NULL,
    .affineAnims = gDummySpriteAffineAnimTable,
    .callback = SpriteCB_SeenOwnInfo,
};
static const struct SpriteTemplate gSpriteTemplate_83A059C =
{
    .tileTag = 4096,
    .paletteTag = 4096,
    .oam = &gOamData_83A042C,
    .anims = gSpriteAnimTable_83A04F8,
    .images = NULL,
    .affineAnims = gDummySpriteAffineAnimTable,
    .callback = SpriteCB_SeenOwnInfo,
};
static void SpriteCB_DexListStartMenuCursor(struct Sprite *);
static const struct SpriteTemplate gSpriteTemplate_83A05B4 =
{
    .tileTag = 4096,
    .paletteTag = 4096,
    .oam = &gOamData_83A042C,
    .anims = gSpriteAnimTable_83A0520,
    .images = NULL,
    .affineAnims = gDummySpriteAffineAnimTable,
    .callback = SpriteCB_DexListStartMenuCursor,
};
static const struct CompressedSpriteSheet sInterfaceSpriteSheet[] =
{
    {gPokedexMenu2_Gfx, 0x1F00, 0x1000},
    {NULL, 0, 0},
};
#if LEARNER_DEMO
static void LoadLearnerDexSprites(void)
{
    struct CompressedSpriteSheet sheet = sInterfaceSpriteSheet[0];
    if (Learner_GetLanguage())
        sheet.data = Learner_GetLanguage() == 1 ? gLearnerDexSpriteTilesRu : gLearnerDexSpriteTilesDe;
    LoadCompressedObjectPic(&sheet);
}
#endif

static const struct SpritePalette sInterfaceSpritePalette[] =
{
    {gPokedexMenu_Pal, 0x1000},
    {NULL, 0},
};
static const u8 gUnknown_083A05EC[] = {2, 4, 8, 16, 32};
static const u8 gUnknown_083A05F1[] = {16, 8, 4, 2, 1};
const u8 gEmptySpacce_83A05F6[] = {0, 0};  // Padding, maybe?
static const u8 gUnknown_083A05F8[] = _("");
#if ENGLISH
#include "data/pokedex_entries_en.h"
#elif GERMAN
#include "data/pokedex_entries_de.h"
#endif
static const u16 sSizeScreenSilhouette_Pal[16] = {0};
static const u8 *const sMonFootprintTable[] =
{
    gMonFootprint_Bulbasaur,
    gMonFootprint_Bulbasaur,
    gMonFootprint_Ivysaur,
    gMonFootprint_Venusaur,
    gMonFootprint_Charmander,
    gMonFootprint_Charmeleon,
    gMonFootprint_Charizard,
    gMonFootprint_Squirtle,
    gMonFootprint_Wartortle,
    gMonFootprint_Blastoise,
    gMonFootprint_Caterpie,
    gMonFootprint_Metapod,
    gMonFootprint_Butterfree,
    gMonFootprint_Weedle,
    gMonFootprint_Kakuna,
    gMonFootprint_Beedrill,
    gMonFootprint_Pidgey,
    gMonFootprint_Pidgeotto,
    gMonFootprint_Pidgeot,
    gMonFootprint_Rattata,
    gMonFootprint_Raticate,
    gMonFootprint_Spearow,
    gMonFootprint_Fearow,
    gMonFootprint_Ekans,
    gMonFootprint_Arbok,
    gMonFootprint_Pikachu,
    gMonFootprint_Raichu,
    gMonFootprint_Sandshrew,
    gMonFootprint_Sandslash,
    gMonFootprint_NidoranF,
    gMonFootprint_Nidorina,
    gMonFootprint_Nidoqueen,
    gMonFootprint_NidoranM,
    gMonFootprint_Nidorino,
    gMonFootprint_Nidoking,
    gMonFootprint_Clefairy,
    gMonFootprint_Clefable,
    gMonFootprint_Vulpix,
    gMonFootprint_Ninetales,
    gMonFootprint_Jigglypuff,
    gMonFootprint_Wigglytuff,
    gMonFootprint_Zubat,
    gMonFootprint_Golbat,
    gMonFootprint_Oddish,
    gMonFootprint_Gloom,
    gMonFootprint_Vileplume,
    gMonFootprint_Paras,
    gMonFootprint_Parasect,
    gMonFootprint_Venonat,
    gMonFootprint_Venomoth,
    gMonFootprint_Diglett,
    gMonFootprint_Dugtrio,
    gMonFootprint_Meowth,
    gMonFootprint_Persian,
    gMonFootprint_Psyduck,
    gMonFootprint_Golduck,
    gMonFootprint_Mankey,
    gMonFootprint_Primeape,
    gMonFootprint_Growlithe,
    gMonFootprint_Arcanine,
    gMonFootprint_Poliwag,
    gMonFootprint_Poliwhirl,
    gMonFootprint_Poliwrath,
    gMonFootprint_Abra,
    gMonFootprint_Kadabra,
    gMonFootprint_Alakazam,
    gMonFootprint_Machop,
    gMonFootprint_Machoke,
    gMonFootprint_Machamp,
    gMonFootprint_Bellsprout,
    gMonFootprint_Weepinbell,
    gMonFootprint_Victreebel,
    gMonFootprint_Tentacool,
    gMonFootprint_Tentacruel,
    gMonFootprint_Geodude,
    gMonFootprint_Graveler,
    gMonFootprint_Golem,
    gMonFootprint_Ponyta,
    gMonFootprint_Rapidash,
    gMonFootprint_Slowpoke,
    gMonFootprint_Slowbro,
    gMonFootprint_Magnemite,
    gMonFootprint_Magneton,
    gMonFootprint_Farfetchd,
    gMonFootprint_Doduo,
    gMonFootprint_Dodrio,
    gMonFootprint_Seel,
    gMonFootprint_Dewgong,
    gMonFootprint_Grimer,
    gMonFootprint_Muk,
    gMonFootprint_Shellder,
    gMonFootprint_Cloyster,
    gMonFootprint_Gastly,
    gMonFootprint_Haunter,
    gMonFootprint_Gengar,
    gMonFootprint_Onix,
    gMonFootprint_Drowzee,
    gMonFootprint_Hypno,
    gMonFootprint_Krabby,
    gMonFootprint_Kingler,
    gMonFootprint_Voltorb,
    gMonFootprint_Electrode,
    gMonFootprint_Exeggcute,
    gMonFootprint_Exeggutor,
    gMonFootprint_Cubone,
    gMonFootprint_Marowak,
    gMonFootprint_Hitmonlee,
    gMonFootprint_Hitmonchan,
    gMonFootprint_Lickitung,
    gMonFootprint_Koffing,
    gMonFootprint_Weezing,
    gMonFootprint_Rhyhorn,
    gMonFootprint_Rhydon,
    gMonFootprint_Chansey,
    gMonFootprint_Tangela,
    gMonFootprint_Kangaskhan,
    gMonFootprint_Horsea,
    gMonFootprint_Seadra,
    gMonFootprint_Goldeen,
    gMonFootprint_Seaking,
    gMonFootprint_Staryu,
    gMonFootprint_Starmie,
    gMonFootprint_Mrmime,
    gMonFootprint_Scyther,
    gMonFootprint_Jynx,
    gMonFootprint_Electabuzz,
    gMonFootprint_Magmar,
    gMonFootprint_Pinsir,
    gMonFootprint_Tauros,
    gMonFootprint_Magikarp,
    gMonFootprint_Gyarados,
    gMonFootprint_Lapras,
    gMonFootprint_Ditto,
    gMonFootprint_Eevee,
    gMonFootprint_Vaporeon,
    gMonFootprint_Jolteon,
    gMonFootprint_Flareon,
    gMonFootprint_Porygon,
    gMonFootprint_Omanyte,
    gMonFootprint_Omastar,
    gMonFootprint_Kabuto,
    gMonFootprint_Kabutops,
    gMonFootprint_Aerodactyl,
    gMonFootprint_Snorlax,
    gMonFootprint_Articuno,
    gMonFootprint_Zapdos,
    gMonFootprint_Moltres,
    gMonFootprint_Dratini,
    gMonFootprint_Dragonair,
    gMonFootprint_Dragonite,
    gMonFootprint_Mewtwo,
    gMonFootprint_Mew,
    gMonFootprint_Chikorita,
    gMonFootprint_Bayleef,
    gMonFootprint_Meganium,
    gMonFootprint_Cyndaquil,
    gMonFootprint_Quilava,
    gMonFootprint_Typhlosion,
    gMonFootprint_Totodile,
    gMonFootprint_Croconaw,
    gMonFootprint_Feraligatr,
    gMonFootprint_Sentret,
    gMonFootprint_Furret,
    gMonFootprint_Hoothoot,
    gMonFootprint_Noctowl,
    gMonFootprint_Ledyba,
    gMonFootprint_Ledian,
    gMonFootprint_Spinarak,
    gMonFootprint_Ariados,
    gMonFootprint_Crobat,
    gMonFootprint_Chinchou,
    gMonFootprint_Lanturn,
    gMonFootprint_Pichu,
    gMonFootprint_Cleffa,
    gMonFootprint_Igglybuff,
    gMonFootprint_Togepi,
    gMonFootprint_Togetic,
    gMonFootprint_Natu,
    gMonFootprint_Xatu,
    gMonFootprint_Mareep,
    gMonFootprint_Flaaffy,
    gMonFootprint_Ampharos,
    gMonFootprint_Bellossom,
    gMonFootprint_Marill,
    gMonFootprint_Azumarill,
    gMonFootprint_Sudowoodo,
    gMonFootprint_Politoed,
    gMonFootprint_Hoppip,
    gMonFootprint_Skiploom,
    gMonFootprint_Jumpluff,
    gMonFootprint_Aipom,
    gMonFootprint_Sunkern,
    gMonFootprint_Sunflora,
    gMonFootprint_Yanma,
    gMonFootprint_Wooper,
    gMonFootprint_Quagsire,
    gMonFootprint_Espeon,
    gMonFootprint_Umbreon,
    gMonFootprint_Murkrow,
    gMonFootprint_Slowking,
    gMonFootprint_Misdreavus,
    gMonFootprint_Unown,
    gMonFootprint_Wobbuffet,
    gMonFootprint_Girafarig,
    gMonFootprint_Pineco,
    gMonFootprint_Forretress,
    gMonFootprint_Dunsparce,
    gMonFootprint_Gligar,
    gMonFootprint_Steelix,
    gMonFootprint_Snubbull,
    gMonFootprint_Granbull,
    gMonFootprint_Qwilfish,
    gMonFootprint_Scizor,
    gMonFootprint_Shuckle,
    gMonFootprint_Heracross,
    gMonFootprint_Sneasel,
    gMonFootprint_Teddiursa,
    gMonFootprint_Ursaring,
    gMonFootprint_Slugma,
    gMonFootprint_Magcargo,
    gMonFootprint_Swinub,
    gMonFootprint_Piloswine,
    gMonFootprint_Corsola,
    gMonFootprint_Remoraid,
    gMonFootprint_Octillery,
    gMonFootprint_Delibird,
    gMonFootprint_Mantine,
    gMonFootprint_Skarmory,
    gMonFootprint_Houndour,
    gMonFootprint_Houndoom,
    gMonFootprint_Kingdra,
    gMonFootprint_Phanpy,
    gMonFootprint_Donphan,
    gMonFootprint_Porygon2,
    gMonFootprint_Stantler,
    gMonFootprint_Smeargle,
    gMonFootprint_Tyrogue,
    gMonFootprint_Hitmontop,
    gMonFootprint_Smoochum,
    gMonFootprint_Elekid,
    gMonFootprint_Magby,
    gMonFootprint_Miltank,
    gMonFootprint_Blissey,
    gMonFootprint_Raikou,
    gMonFootprint_Entei,
    gMonFootprint_Suicune,
    gMonFootprint_Larvitar,
    gMonFootprint_Pupitar,
    gMonFootprint_Tyranitar,
    gMonFootprint_Lugia,
    gMonFootprint_HoOh,
    gMonFootprint_Celebi,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_QuestionMark,
    gMonFootprint_Treecko,
    gMonFootprint_Grovyle,
    gMonFootprint_Sceptile,
    gMonFootprint_Torchic,
    gMonFootprint_Combusken,
    gMonFootprint_Blaziken,
    gMonFootprint_Mudkip,
    gMonFootprint_Marshtomp,
    gMonFootprint_Swampert,
    gMonFootprint_Poochyena,
    gMonFootprint_Mightyena,
    gMonFootprint_Zigzagoon,
    gMonFootprint_Linoone,
    gMonFootprint_Wurmple,
    gMonFootprint_Silcoon,
    gMonFootprint_Beautifly,
    gMonFootprint_Cascoon,
    gMonFootprint_Dustox,
    gMonFootprint_Lotad,
    gMonFootprint_Lombre,
    gMonFootprint_Ludicolo,
    gMonFootprint_Seedot,
    gMonFootprint_Nuzleaf,
    gMonFootprint_Shiftry,
    gMonFootprint_Nincada,
    gMonFootprint_Ninjask,
    gMonFootprint_Shedinja,
    gMonFootprint_Taillow,
    gMonFootprint_Swellow,
    gMonFootprint_Shroomish,
    gMonFootprint_Breloom,
    gMonFootprint_Spinda,
    gMonFootprint_Wingull,
    gMonFootprint_Pelipper,
    gMonFootprint_Surskit,
    gMonFootprint_Masquerain,
    gMonFootprint_Wailmer,
    gMonFootprint_Wailord,
    gMonFootprint_Skitty,
    gMonFootprint_Delcatty,
    gMonFootprint_Kecleon,
    gMonFootprint_Baltoy,
    gMonFootprint_Claydol,
    gMonFootprint_Nosepass,
    gMonFootprint_Torkoal,
    gMonFootprint_Sableye,
    gMonFootprint_Barboach,
    gMonFootprint_Whiscash,
    gMonFootprint_Luvdisc,
    gMonFootprint_Corphish,
    gMonFootprint_Crawdaunt,
    gMonFootprint_Feebas,
    gMonFootprint_Milotic,
    gMonFootprint_Carvanha,
    gMonFootprint_Sharpedo,
    gMonFootprint_Trapinch,
    gMonFootprint_Vibrava,
    gMonFootprint_Flygon,
    gMonFootprint_Makuhita,
    gMonFootprint_Hariyama,
    gMonFootprint_Electrike,
    gMonFootprint_Manectric,
    gMonFootprint_Numel,
    gMonFootprint_Camerupt,
    gMonFootprint_Spheal,
    gMonFootprint_Sealeo,
    gMonFootprint_Walrein,
    gMonFootprint_Cacnea,
    gMonFootprint_Cacturne,
    gMonFootprint_Snorunt,
    gMonFootprint_Glalie,
    gMonFootprint_Lunatone,
    gMonFootprint_Solrock,
    gMonFootprint_Azurill,
    gMonFootprint_Spoink,
    gMonFootprint_Grumpig,
    gMonFootprint_Plusle,
    gMonFootprint_Minun,
    gMonFootprint_Mawile,
    gMonFootprint_Meditite,
    gMonFootprint_Medicham,
    gMonFootprint_Swablu,
    gMonFootprint_Altaria,
    gMonFootprint_Wynaut,
    gMonFootprint_Duskull,
    gMonFootprint_Dusclops,
    gMonFootprint_Roselia,
    gMonFootprint_Slakoth,
    gMonFootprint_Vigoroth,
    gMonFootprint_Slaking,
    gMonFootprint_Gulpin,
    gMonFootprint_Swalot,
    gMonFootprint_Tropius,
    gMonFootprint_Whismur,
    gMonFootprint_Loudred,
    gMonFootprint_Exploud,
    gMonFootprint_Clamperl,
    gMonFootprint_Huntail,
    gMonFootprint_Gorebyss,
    gMonFootprint_Absol,
    gMonFootprint_Shuppet,
    gMonFootprint_Banette,
    gMonFootprint_Seviper,
    gMonFootprint_Zangoose,
    gMonFootprint_Relicanth,
    gMonFootprint_Aron,
    gMonFootprint_Lairon,
    gMonFootprint_Aggron,
    gMonFootprint_Castform,
    gMonFootprint_Volbeat,
    gMonFootprint_Illumise,
    gMonFootprint_Lileep,
    gMonFootprint_Cradily,
    gMonFootprint_Anorith,
    gMonFootprint_Armaldo,
    gMonFootprint_Ralts,
    gMonFootprint_Kirlia,
    gMonFootprint_Gardevoir,
    gMonFootprint_Bagon,
    gMonFootprint_Shelgon,
    gMonFootprint_Salamence,
    gMonFootprint_Beldum,
    gMonFootprint_Metang,
    gMonFootprint_Metagross,
    gMonFootprint_Regirock,
    gMonFootprint_Regice,
    gMonFootprint_Registeel,
    gMonFootprint_Kyogre,
    gMonFootprint_Groudon,
    gMonFootprint_Rayquaza,
    gMonFootprint_Latias,
    gMonFootprint_Latios,
    gMonFootprint_Jirachi,
    gMonFootprint_Deoxys,
    gMonFootprint_Chimecho,
    gMonFootprint_Bulbasaur,
};
static const u8 sText_ClearTo0[] = _("{CLEAR_TO 0}");
const u8 gUnknown_083B555C[] = INCBIN_U8("graphics/unknown/unknown_3B555C.bin");
static const struct OamData sOamData_MonOrTrainerPic =
{
    .y = 0,
    .affineMode = 0,
    .objMode = 0,
    .mosaic = 0,
    .bpp = 0,
    .shape = 0,
    .x = 0,
    .matrixNum = 0,
    .size = 3,
    .tileNum = 0,
    .priority = 1,
    .paletteNum = 0,
    .affineParam = 0,
};

static void *const sMonOrTrainerPicDecompressDestPtrs[] =
{
    ePokedexGraphicsBuffer + 0x0000,
    ePokedexGraphicsBuffer + 0x4000,
    ePokedexGraphicsBuffer + 0x8000,
    ePokedexGraphicsBuffer + 0xC000,
};

static const struct SpriteFrameImage sSpriteFrameImages_MonOrTrainerPic_0[] =
{
    {ePokedexGraphicsBuffer + 0x0000, 0x800},
    {ePokedexGraphicsBuffer + 0x0800, 0x800},
    {ePokedexGraphicsBuffer + 0x1000, 0x800},
    {ePokedexGraphicsBuffer + 0x1800, 0x800},
    {ePokedexGraphicsBuffer + 0x2000, 0x800},
    {ePokedexGraphicsBuffer + 0x2800, 0x800},
    {ePokedexGraphicsBuffer + 0x3000, 0x800},
    {ePokedexGraphicsBuffer + 0x3800, 0x800},
    {ePokedexGraphicsBuffer + 0x4000, 0x800},
    {ePokedexGraphicsBuffer + 0x4800, 0x800},
    {ePokedexGraphicsBuffer + 0x5000, 0x800},
    {ePokedexGraphicsBuffer + 0x5800, 0x800},
    {ePokedexGraphicsBuffer + 0x6000, 0x800},
    {ePokedexGraphicsBuffer + 0x6800, 0x800},
    {ePokedexGraphicsBuffer + 0x7000, 0x800},
    {ePokedexGraphicsBuffer + 0x7800, 0x800},
};

static const struct SpriteFrameImage sSpriteFrameImages_MonOrTrainerPic_1[] =
{
    {ePokedexGraphicsBuffer + 0x4000, 0x800},
    {ePokedexGraphicsBuffer + 0x4800, 0x800},
    {ePokedexGraphicsBuffer + 0x5000, 0x800},
    {ePokedexGraphicsBuffer + 0x5800, 0x800},
    {ePokedexGraphicsBuffer + 0x6000, 0x800},
    {ePokedexGraphicsBuffer + 0x6800, 0x800},
    {ePokedexGraphicsBuffer + 0x7000, 0x800},
    {ePokedexGraphicsBuffer + 0x7800, 0x800},
    {ePokedexGraphicsBuffer + 0x8000, 0x800},
    {ePokedexGraphicsBuffer + 0x8800, 0x800},
    {ePokedexGraphicsBuffer + 0x9000, 0x800},
    {ePokedexGraphicsBuffer + 0x9800, 0x800},
    {ePokedexGraphicsBuffer + 0xA000, 0x800},
    {ePokedexGraphicsBuffer + 0xA800, 0x800},
    {ePokedexGraphicsBuffer + 0xB000, 0x800},
    {ePokedexGraphicsBuffer + 0xB800, 0x800},
};

static const struct SpriteFrameImage sSpriteFrameImages_MonOrTrainerPic_2[] =
{
    {ePokedexGraphicsBuffer + 0x8000, 0x800},
    {ePokedexGraphicsBuffer + 0x8800, 0x800},
    {ePokedexGraphicsBuffer + 0x9000, 0x800},
    {ePokedexGraphicsBuffer + 0x9800, 0x800},
    {ePokedexGraphicsBuffer + 0xA000, 0x800},
    {ePokedexGraphicsBuffer + 0xA800, 0x800},
    {ePokedexGraphicsBuffer + 0xB000, 0x800},
    {ePokedexGraphicsBuffer + 0xB800, 0x800},
    {ePokedexGraphicsBuffer + 0xC000, 0x800},
    {ePokedexGraphicsBuffer + 0xC800, 0x800},
    {ePokedexGraphicsBuffer + 0xD000, 0x800},
    {ePokedexGraphicsBuffer + 0xD800, 0x800},
    {ePokedexGraphicsBuffer + 0xE000, 0x800},
    {ePokedexGraphicsBuffer + 0xE800, 0x800},
    {ePokedexGraphicsBuffer + 0xF000, 0x800},
    {ePokedexGraphicsBuffer + 0xF800, 0x800},
};

static const struct SpriteFrameImage sSpriteFrameImages_MonOrTrainerPic_3[] =
{
    {ePokedexGraphicsBuffer + 0xC000, 0x800},
    {ePokedexGraphicsBuffer + 0xC800, 0x800},
    {ePokedexGraphicsBuffer + 0xD000, 0x800},
    {ePokedexGraphicsBuffer + 0xD800, 0x800},
    {ePokedexGraphicsBuffer + 0xE000, 0x800},
    {ePokedexGraphicsBuffer + 0xE800, 0x800},
    {ePokedexGraphicsBuffer + 0xF000, 0x800},
    {ePokedexGraphicsBuffer + 0xF800, 0x800},
    // UB: may overlap ePokedexView1-4
    {ePokedexGraphicsBuffer + 0x10000, 0x800},
    {ePokedexGraphicsBuffer + 0x10800, 0x800},
    {ePokedexGraphicsBuffer + 0x11000, 0x800},
    {ePokedexGraphicsBuffer + 0x11800, 0x800},
    {ePokedexGraphicsBuffer + 0x12000, 0x800},
    {ePokedexGraphicsBuffer + 0x12800, 0x800},
    {ePokedexGraphicsBuffer + 0x13000, 0x800},
    {ePokedexGraphicsBuffer + 0x13800, 0x800},
};

static const struct SpriteFrameImage *const sSpriteFrameImages_MonOrTrainerPic[] =
{
    sSpriteFrameImages_MonOrTrainerPic_0,
    sSpriteFrameImages_MonOrTrainerPic_1,
    sSpriteFrameImages_MonOrTrainerPic_2,
    sSpriteFrameImages_MonOrTrainerPic_3,
};

static void _SpriteCB_Dummy(struct Sprite *);

static const struct SpriteTemplate sMonOrTrainerPicSpriteTemplate =
{
    .tileTag = 0xFFFF,
    .paletteTag = 0,
    .oam = &sOamData_MonOrTrainerPic,
    .anims = NULL,
    .images = sSpriteFrameImages_MonOrTrainerPic_0,
    .affineAnims = gDummySpriteAffineAnimTable,
    .callback = _SpriteCB_Dummy,
};

// First character in range followed by number of characters in range for upper and lowercase
static const u8 sLetterSearchRanges[][4] =
{
    {0,      0, 0,      0},
    {CHAR_A, 3, CHAR_a, 3},
    {CHAR_D, 3, CHAR_d, 3},
    {CHAR_G, 3, CHAR_g, 3},
    {CHAR_J, 3, CHAR_j, 3},
    {CHAR_M, 3, CHAR_m, 3},
    {CHAR_P, 3, CHAR_p, 3},
    {CHAR_S, 3, CHAR_s, 3},
    {CHAR_V, 3, CHAR_v, 3},
    {CHAR_Y, 2, CHAR_y, 2},
};
static const struct SearchMenuTopBarItem sSearchMenuTopBarItems[] =
{
    {DexText_SearchForPoke, 0,  0, 5},
    {DexText_SwitchDex,     6,  0, 5},
    {DexText_ReturnToDex,  12,  0, 5},
};
static const struct SearchMenuItem sSearchMenuItems[] =
{
    {DexText_ListByABC,           0,  2,  5,  5,  2, 12},
    {DexText_ListByColor,         0,  4,  5,  5,  4, 12},
    {DexText_ListByType,          0,  6,  5,  5,  6,  6},
    {DexText_ListByType,          0,  6,  5, 11,  6,  6},
    {DexText_SelectDexList,       0,  8,  5,  5,  8, 12},
    {DexText_SelectDexMode,       0, 10,  5,  5, 10, 12},
    {DexText_ExecuteSearchSwitch, 0, 12,  5,  0,  0,  0},
};
static const u8 sSearchMovementMap_SearchNatDex[][4] =
{
    {0xFF, 0xFF, 0xFF,    1},
    {0xFF, 0xFF,    0,    2},
    {0xFF,    3,    1,    4},
    {   2, 0xFF,    1,    4},
    {0xFF, 0xFF,    2,    5},
    {0xFF, 0xFF,    4,    6},
    {0xFF, 0xFF,    5, 0xFF},
};
static const u8 sSearchMovementMap_ShiftNatDex[][4] =
{
    {0xFF, 0xFF, 0xFF, 0xFF},
    {0xFF, 0xFF, 0xFF, 0xFF},
    {0xFF, 0xFF, 0xFF, 0xFF},
    {0xFF, 0xFF, 0xFF, 0xFF},
    {0xFF, 0xFF, 0xFF,    5},
    {0xFF, 0xFF,    4,    6},
    {0xFF, 0xFF,    5, 0xFF},
};
static const u8 sSearchMovementMap_SearchHoennDex[][4] =
{
    {0xFF, 0xFF, 0xFF,    1},
    {0xFF, 0xFF,    0,    2},
    {0xFF,    3,    1,    4},
    {   2, 0xFF,    1,    4},
    {0xFF, 0xFF,    2,    6},
    {0xFF, 0xFF, 0xFF, 0xFF},
    {0xFF, 0xFF,    4, 0xFF},
};
static const u8 sSearchMovementMap_ShiftHoennDex[][4] =
{
    {0xFF, 0xFF, 0xFF, 0xFF},
    {0xFF, 0xFF, 0xFF, 0xFF},
    {0xFF, 0xFF, 0xFF, 0xFF},
    {0xFF, 0xFF, 0xFF, 0xFF},
    {0xFF, 0xFF, 0xFF,    6},
    {0xFF, 0xFF, 0xFF, 0xFF},
    {0xFF, 0xFF,    4, 0xFF},
};
static const struct SearchOptionText sDexModeOptions[] =
{
    {DexText_HoennDex2,    DexText_HoennDex},
    {DexText_NationalDex2, DexText_NationalDex},
    {NULL, NULL},
};
static const struct SearchOptionText sDexOrderOptions[] =
{
    {DexText_ListByNumber,          DexText_NumericalMode},
    {DexText_ListByABC2,            DexText_ABCMode},
    {DexText_ListByHeavyToLightest, DexText_HeaviestMode},
    {DexText_ListByLightToHeaviest, DexText_LightestMode},
    {DexText_ListByTallToSmallest,  DexText_TallestMode},
    {DexText_ListBySmallToTallest,  DexText_SmallestMode},
    {NULL, NULL},
};
static const struct SearchOptionText sDexSearchNameOptions[] =
{
    {DexText_Terminator5, DexText_DontSpecify},
    {DexText_Terminator5, DexText_ABC},
    {DexText_Terminator5, DexText_DEF},
    {DexText_Terminator5, DexText_GHI},
    {DexText_Terminator5, DexText_JKL},
    {DexText_Terminator5, DexText_MNO},
    {DexText_Terminator5, DexText_PQR},
    {DexText_Terminator5, DexText_STU},
    {DexText_Terminator5, DexText_VWX},
    {DexText_Terminator5, DexText_YZ},
    {NULL, NULL},
};
static const struct SearchOptionText sDexSearchColorOptions[] =
{
    {DexText_Terminator5, DexText_DontSpecify},
    {DexText_Terminator5, DexText_Red},
    {DexText_Terminator5, DexText_Blue},
    {DexText_Terminator5, DexText_Yellow},
    {DexText_Terminator5, DexText_Green},
    {DexText_Terminator5, DexText_Black},
    {DexText_Terminator5, DexText_Brown},
    {DexText_Terminator5, DexText_Purple},
    {DexText_Terminator5, DexText_Gray},
    {DexText_Terminator5, DexText_White},
    {DexText_Terminator5, DexText_Pink},
    {NULL, NULL},
};
static const struct SearchOptionText sDexSearchTypeOptions[] =
{
    {DexText_Terminator5, DexText_None},
    {DexText_Terminator5, gTypeNames[TYPE_NORMAL]},
    {DexText_Terminator5, gTypeNames[TYPE_FIGHTING]},
    {DexText_Terminator5, gTypeNames[TYPE_FLYING]},
    {DexText_Terminator5, gTypeNames[TYPE_POISON]},
    {DexText_Terminator5, gTypeNames[TYPE_GROUND]},
    {DexText_Terminator5, gTypeNames[TYPE_ROCK]},
    {DexText_Terminator5, gTypeNames[TYPE_BUG]},
    {DexText_Terminator5, gTypeNames[TYPE_GHOST]},
    {DexText_Terminator5, gTypeNames[TYPE_STEEL]},
    {DexText_Terminator5, gTypeNames[TYPE_FIRE]},
    {DexText_Terminator5, gTypeNames[TYPE_WATER]},
    {DexText_Terminator5, gTypeNames[TYPE_GRASS]},
    {DexText_Terminator5, gTypeNames[TYPE_ELECTRIC]},
    {DexText_Terminator5, gTypeNames[TYPE_PSYCHIC]},
    {DexText_Terminator5, gTypeNames[TYPE_ICE]},
    {DexText_Terminator5, gTypeNames[TYPE_DRAGON]},
    {DexText_Terminator5, gTypeNames[TYPE_DARK]},
    {NULL, NULL},
};
static const u8 sPokedexModes[] = {0, 1};
static const u8 sOrderOptions[] = {0, 1, 2, 3, 4, 5};
static const u8 sDexSearchTypeIds[] = {0xFF, 0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12, 13, 14, 15, 16, 17};
static const struct SearchOption sSearchOptions[] =
{
    { sDexSearchNameOptions,  6,  7, 10},
    { sDexSearchColorOptions,  8,  9, 11},
    { sDexSearchTypeOptions, 10, 11, 18},
    { sDexSearchTypeOptions, 12, 13, 18},
    { sDexOrderOptions,  4,  5,  6},
    { sDexModeOptions,  2,  3,  2},
};
static const u8 gUnknown_083B5AAC[] = _("{STR_VAR_1}{CLEAR_TO 43}");
static const u8 gUnknown_083B5AB2[] = _("{STR_VAR_1}{CLEAR_TO 96}");

static void MainCB(void);
static void Task_PokedexShowMainScreen(u8 taskId);
static void Task_PokedexMainScreen(u8 taskId);
static void Task_WaitForScroll(u8 taskId);
static void Task_PokedexMainScreenMenu(u8 taskId);
static void Task_OpenInfoScreenAfterMonMovement(u8 taskId);
static void Task_WaitForExitInfoScreen(u8 taskId);
static void Task_WaitForExitSearch(u8 taskId);
static void Task_ClosePokedex(u8 taskId);
static void Task_OpenSearchResults(u8 taskId);
static void Task_PokedexResultsScreen(u8 taskId);
static void Task_WaitForSearchResultsScroll(u8 taskId);
static void Task_PokedexResultsScreenMenu(u8 taskId);
static void Task_OpenSearchResultsInfoScreenAfterMonMovement(u8 taskId);
static void Task_WaitForExitSearchResultsInfoScreen(u8 taskId);
static void Task_PokedexResultsScreenReturnToMainScreen(u8 taskId);
static void Task_PokedexResultsScreenExitPokedex(u8 taskId);
static bool8 LoadPokedexListPage(u8 a);
static void LoadPokedexBgPalette(void);
static void SortPokedex(u8 dexMode, u8 sortMode);
static void CreateMonDexNum(u16 entryNum, u8 x, u8 y, u16 screenBase);
static void CreateCaughtBall(u16 owned, u8 x, u8 y, u16 screenBase);
static u8 CreateMonName(u16 num, u8 b, u8 c);
static void ClearMonListEntry(u8 x, u8 y, u16 screenBase);
static void CreateMonSpritesAtPos(u16 selectedMon, u16 b);
static bool8 UpdateDexListScroll(u8 direction, u8 monMoveIncrement, u8 scrollTimerMax);
static u16 TryDoPokedexScroll(u16 a, u16 b);
static void UpdateSelectedMonSpriteId(void);
static u8 TryDoInfoScreenScroll(void);
static u8 ClearMonSprites(void);
static u16 GetPokemonSpriteToDisplay(u16 species);
static u32 CreatePokedexMonSprite(u16 num, s16 x, s16 y);
static void CreateInterfaceSprites(u8 a);
static void SpriteCB_MoveMonForInfoScreen(struct Sprite *sprite);
static void SpriteCB_PokedexListMonSprite(struct Sprite *sprite);
static u8 LoadInfoScreen(struct PokedexListItem *, u8);
static bool8 IsInfoScreenScrolling(u8 taskId);
static u8 sub_808F284(struct PokedexListItem *, u8);
#if LEARNER_DEMO
static const u8 *LearnerDexCategory(u16 dexNum, const u8 *fallback);
static const u8 *LearnerDexDescription(u16 dexNum, u8 page, const u8 *fallback);
static void PrintLearnerDexMeasurements(u16 dexNum, bool8 owned);
#endif
static void Task_InitPageScreenMultistep(u8 taskId);
static void Task_PageScreenProcessInput(u8 taskId);
static void Task_LoadInfoScreenWaitForFade(u8 taskId);
static void Task_ClosePageScreen(u8 taskId);
static void Task_InitAreaScreenMultistep(u8 taskId);
static void Task_AreaScreenProcessInput(u8 taskId);
static void sub_808FA00(u8 taskId);
static void Task_InitCryScreenMultistep(u8 taskId);
static void Task_CryScreenProcessInput(u8 taskId);
static void Task_SwitchScreensFromCryScreen(u8 taskId);
static void LoadPlayArrowPalette(u8 cryPlaying);
static void Task_InitSizeScreenMultistep(u8 taskId);
static void Task_SizeScreenProcessInput(u8 taskId);
static void Task_SwitchScreensFromSizeScreen(u8 taskId);
static void LoadScreenSelectBarMain(u16 screenBase);
static void LoadScreenSelectBarSubmenu(u16 screenBase);
static void HighlightScreenSelectBarItem(u8 a, u16 b);
static void sub_8090644(u8 a, u16 b);
static void sub_8090750(u8);
static void sub_8090A3C(u8);
static void sub_8090B8C(u8);
static void sub_8090C28(struct Sprite *);
static void sub_8090C68(void);
static void ResetOtherVideoRegisters(u16);
static void PrintEntryScreenDexNum(u16 order, u8, u8);
static u8 PrintEntryScreenSpeciesName(u16 num, u8, u8);
static u8 PrintCryScreenSpeciesName(u16 num, u8, u8, u8);
static void UnusedPrintMonName(const u8 *name, u8, u8);
static void sub_8091458(u16 height, u8 i, u8 i1);
static void sub_8091564(u16 weight, u8 i, u8 i1);
void PrintFootprint(u16 num, u16 b, u16 c);
static void sub_80C0DC0(u16 a, u16 b);
static u16 GetNextPosition(u8 direction, u16 position, u16 min, u16 max);
u16 CreateMonSpriteFromNationalDexNumber(u16 num, s16 x, s16 y, u16 paletteNum);
static void Task_LoadSearchMenu(u8 taskId);
static void Task_SwitchToSearchMenuTopBar(u8 taskId);
static void Task_HandleSearchTopBarInput(u8 taskId);
static void Task_SwitchToSearchMenu(u8 taskId);
static void Task_HandleSearchMenuInput(u8 taskId);
static void Task_StartPokedexSearch(u8 taskId);
static void Task_WaitAndCompleteSearch(u8 taskId);
static void Task_SearchCompleteWaitForInput(u8 taskId);
static void Task_SelectSearchMenuItem(u8 taskId);
static void Task_HandleSearchParameterInput(u8 taskId);
static void Task_ExitSearch(u8 taskId);
static void Task_ExitSearchWaitForFade(u8 taskId);
static void HighlightSelectedSearchTopBarItem(u8 topBarItem);
static void HighlightSelectedSearchMenuItem(u8 topBarItem, u8 menuItem);
static void PrintSelectedSearchParameters(u8 taskId);
static void DrawOrEraseSearchParameterBox(bool8 erase);
static void PrintSearchParameterText(u8 taskId);
static u8 GetSearchModeSelection(u8 taskId, u8 b);
static void SetDefaultSearchModeAndOrder(u8 taskId);
static void CreateSearchParameterScrollArrows(u8 taskId);


void ResetPokedex(void)
{
    u16 i;

    sLastSelectedPokemon = 0;
    sPokeBallRotation = 0x40;
    gUnusedPokedexU8 = 0;
    gSaveBlock2.pokedex.mode = 0;
    gSaveBlock2.pokedex.order = 0;
    gSaveBlock2.pokedex.nationalMagic = 0;
    gSaveBlock2.pokedex.unknown2 = 0;
    gSaveBlock2.pokedex.unownPersonality = 0;
    gSaveBlock2.pokedex.spindaPersonality = 0;
    gSaveBlock2.pokedex.unknown3 = 0;
    DisableNationalPokedex();
    for (i = 0; i < DEX_FLAGS_NO; i++)
    {
        gSaveBlock2.pokedex.owned[i] = 0;
        gSaveBlock2.pokedex.seen[i] = 0;
        gSaveBlock1.dexSeen2[i] = 0;
        gSaveBlock1.dexSeen3[i] = 0;
    }
}

void ResetPokedexScrollPositions(void)
{
    sLastSelectedPokemon = 0;
    sPokeBallRotation = 0x40;
}

static void VBlankCB_Pokedex(void)
{
    LoadOam();
    ProcessSpriteCopyRequests();
    TransferPlttBuffer();
}

static void ClearPokedexView(struct PokedexView *pokedexView)
{
    u16 i;

    for (i = 0; i < NATIONAL_DEX_COUNT; i++)
    {
        pokedexView->pokedexList[i].dexNum |= 0xFFFF;
        pokedexView->pokedexList[i].seen = 0;
        pokedexView->pokedexList[i].owned = 0;
    }
    pokedexView->pokedexList[NATIONAL_DEX_COUNT].dexNum = 0;
    pokedexView->pokedexList[NATIONAL_DEX_COUNT].seen = 0;
    pokedexView->pokedexList[NATIONAL_DEX_COUNT].owned = 0;
    pokedexView->pokemonListCount = 0;
    pokedexView->selectedPokemon = 0;
    pokedexView->selectedPokemonBackup = 0;
    pokedexView->dexMode = 0;
    pokedexView->dexModeBackup = 0;
    pokedexView->dexOrder = 0;
    pokedexView->dexOrderBackup = 0;
    pokedexView->seenCount = 0;
    pokedexView->ownCount = 0;
    for (i = 0; i < 4; i++)
        pokedexView->monSpriteIds[i] |= 0xFFFF;
    pokedexView->pokeBallRotationStep = 0;
    pokedexView->pokeBallRotationBackup = 0;
    pokedexView->pokeBallRotation = 0;
    pokedexView->initialVOffset = 0;
    pokedexView->scrollTimer = 0;
    pokedexView->scrollDirection = 0;
    pokedexView->listVOffset = 0;
    pokedexView->listMovingVOffset = 0;
    pokedexView->scrollMonIncrement = 0;
    pokedexView->maxScrollTimer = 0;
    pokedexView->scrollSpeed = 0;
    for (i = 0; i < 4; i++)
        pokedexView->unk63A[i] = 0;
    pokedexView->currentPage = 0;
    pokedexView->currentPageBackup = 0;
    pokedexView->isSearchResults = FALSE;
    pokedexView->selectedScreen = 0;
    pokedexView->screenSwitchState = 0;
    pokedexView->menuIsOpen = 0;
    pokedexView->menuCursorPos = 0;
    pokedexView->menuY = 0;
    for (i = 0; i < 8; i++)
        pokedexView->unk656[i] = 0;
    for (i = 0; i < 8; i++)
        pokedexView->unk65E[i] = 0;
}

void CB2_InitPokedex(void)
{
    switch (gMain.state)
    {
    case 0:
    default:
        SetVBlankCallback(NULL);
        ResetOtherVideoRegisters(0);
        DmaFill16Large(3, 0, (void *)(VRAM + 0x0), VRAM_SIZE, 0x1000);
        DmaClear32(3, OAM, OAM_SIZE);
        DmaClear16(3, PLTT, PLTT_SIZE);
        gMain.state = 1;
        break;
    case 1:
        ScanlineEffect_Stop();
        ResetTasks();
        ResetSpriteData();
        ResetPaletteFade();
        FreeAllSpritePalettes();
        gReservedSpritePaletteCount = 8;
        Text_LoadWindowTemplate(&gWindowTemplate_81E7048);
        InitMenuWindow(&gWindowTemplate_81E7048);
        gMain.state++;
        break;
    case 2:
        switch (Random() & 3)
        {
        case 0:
        default:
            gPokedexView = ePokedexView1;
            break;
        case 1:
            gPokedexView = ePokedexView2;
            break;
        case 2:
            gPokedexView = ePokedexView3;
            break;
        case 3:
            gPokedexView = ePokedexView4;
            break;
        }
        ClearPokedexView(gPokedexView);
        CreateTask(Task_PokedexShowMainScreen, 0);
        gPokedexView->dexMode = gSaveBlock2.pokedex.mode;
        if (!IsNationalPokedexEnabled())
            gPokedexView->dexMode = DEX_MODE_HOENN;
        gPokedexView->dexOrder = gSaveBlock2.pokedex.order;
        gPokedexView->selectedPokemon = sLastSelectedPokemon;
        gPokedexView->pokeBallRotation = sPokeBallRotation;
        gPokedexView->selectedScreen = PAGE_SCREEN;
        gPokedexView->descriptionPageNum = 0;
        if (!IsNationalPokedexEnabled())
        {
            gPokedexView->seenCount = GetHoennPokedexCount(0);
            gPokedexView->ownCount = GetHoennPokedexCount(1);
        }
        else
        {
            gPokedexView->seenCount = GetNationalPokedexCount(0);
            gPokedexView->ownCount = GetNationalPokedexCount(1);
        }
        gPokedexView->initialVOffset = 8;
        gMain.state++;
        break;
    case 3:
        {
            u16 savedIme;

            savedIme = REG_IME;
            REG_IME = 0;
            REG_IE |= INTR_FLAG_VBLANK;
            REG_IME = savedIme;
            REG_DISPSTAT |= DISPSTAT_VBLANK_INTR;
            SetVBlankCallback(VBlankCB_Pokedex);
            SetMainCallback2(MainCB);
            SortPokedex(gPokedexView->dexMode, gPokedexView->dexOrder);
            m4aMPlayVolumeControl(&gMPlayInfo_BGM, 0xFFFF, 0x80);
        }
        break;
    }
}

UNUSED
u8 unref_sub_808C540(void (*func)(u8))
{
    u16 savedIme;
    u8 taskId;

    SetVBlankCallback(NULL);
    ResetOtherVideoRegisters(0x200);
    ScanlineEffect_Stop();
    ResetTasks();
    ResetPaletteFade();
    savedIme = REG_IME;
    REG_IME = 0;
    REG_IE |= INTR_FLAG_VBLANK;
    REG_IME = savedIme;
    REG_DISPSTAT |= DISPSTAT_VBLANK_INTR;
    SetVBlankCallback(VBlankCB_Pokedex);
    SetMainCallback2(MainCB);
    if (!gPokedexView->currentPageBackup)
        taskId = CreateTask(Task_WaitForExitInfoScreen, 0);
    else
        taskId = CreateTask(Task_WaitForExitSearchResultsInfoScreen, 0);
    gTasks[taskId].data[0] = CreateTask(func, 0);
    return gTasks[taskId].data[0];
}

static void MainCB(void)
{
    RunTasks();
    AnimateSprites();
    BuildOamBuffer();
    UpdatePaletteFade();
}

static void Task_PokedexShowMainScreen(u8 taskId)
{
    gPokedexView->isSearchResults = FALSE;
    if (LoadPokedexListPage(0))
        gTasks[taskId].func = Task_PokedexMainScreen;
}

//Hide menu and process input on main screen
void Task_PokedexMainScreen(u8 taskId)
{
    REG_BG0VOFS = gPokedexView->menuY;

    //If menu is open, slide it down, off screen
    if (gPokedexView->menuY)
        gPokedexView->menuY -= 8;
    else
    {
        if (JOY_NEW(A_BUTTON) && gPokedexView->pokedexList[gPokedexView->selectedPokemon].seen)
        {
            UpdateSelectedMonSpriteId();
            BeginNormalPaletteFade(
              ~(1 << (gSprites[gPokedexView->selectedMonSpriteId].oam.paletteNum + 16)),
              0, 0, 16, RGB(0, 0, 0));
            gSprites[gPokedexView->selectedMonSpriteId].callback = SpriteCB_MoveMonForInfoScreen;
            gTasks[taskId].func = Task_OpenInfoScreenAfterMonMovement;
            PlaySE(SE_PIN);
        }
        else if (JOY_NEW(START_BUTTON))
        {
            //Open menu
            gPokedexView->menuY = 0;
            gPokedexView->menuIsOpen = 1;
            gPokedexView->menuCursorPos = 0;
            gTasks[taskId].func = Task_PokedexMainScreenMenu;
            PlaySE(SE_SELECT);
        }
        else if (JOY_NEW(SELECT_BUTTON))
        {
            PlaySE(SE_SELECT);
            BeginNormalPaletteFade(0xFFFFFFFF, 0, 0, 16, RGB(0, 0, 0));
            gTasks[taskId].data[0] = LoadSearchMenu();
            gPokedexView->screenSwitchState = 0;
            gPokedexView->pokeBallRotationBackup = gPokedexView->pokeBallRotation;
            gPokedexView->selectedPokemonBackup = gPokedexView->selectedPokemon;
            gPokedexView->dexModeBackup = gPokedexView->dexMode;
            gPokedexView->dexOrderBackup = gPokedexView->dexOrder;
            gTasks[taskId].func = Task_WaitForExitSearch;
            PlaySE(SE_PC_LOGIN);
        }
        else if (JOY_NEW(B_BUTTON))
        {
            BeginNormalPaletteFade(0xFFFFFFFF, 0, 0, 16, RGB(0, 0, 0));
            gTasks[taskId].func = Task_ClosePokedex;
            PlaySE(SE_PC_OFF);
        }
        else
        {
            //Handle D-pad
            gPokedexView->selectedPokemon = TryDoPokedexScroll(gPokedexView->selectedPokemon, 0xE);
            if (gPokedexView->scrollTimer)
                gTasks[taskId].func = Task_WaitForScroll;
        }
    }
}

static void Task_WaitForScroll(u8 taskId)
{
    if (UpdateDexListScroll(gPokedexView->scrollDirection,
            gPokedexView->scrollMonIncrement,
            gPokedexView->maxScrollTimer))
        gTasks[taskId].func = Task_PokedexMainScreen;
}

//Bring up menu and process menu input
static void Task_PokedexMainScreenMenu(u8 taskId)
{
    REG_BG0VOFS = gPokedexView->menuY;

    //If menu is not open, slide it up, on screen
    if (gPokedexView->menuY != 80)
        gPokedexView->menuY += 8;
    else
    {
        if (JOY_NEW(A_BUTTON))
        {
            switch (gPokedexView->menuCursorPos)
            {
            case 0: //BACK TO LIST
            default:
                gMain.newKeys |= START_BUTTON;  //Exit menu
                break;
            case 1: //LIST TOP
                gPokedexView->selectedPokemon = 0;
                gPokedexView->pokeBallRotation = 0x40;
                ClearMonSprites();
                CreateMonSpritesAtPos(gPokedexView->selectedPokemon, 0xE);
                gMain.newKeys |= START_BUTTON;  //Exit menu
                break;
            case 2: //LIST BOTTOM
                gPokedexView->selectedPokemon = gPokedexView->pokemonListCount - 1;
                gPokedexView->pokeBallRotation = gPokedexView->pokemonListCount * 16 + 0x30;
                ClearMonSprites();
                CreateMonSpritesAtPos(gPokedexView->selectedPokemon, 0xE);
                gMain.newKeys |= START_BUTTON;  //Exit menu
                break;
            case 3: //CLOSE POKEDEX
                BeginNormalPaletteFade(0xFFFFFFFF, 0, 0, 16, RGB(0, 0, 0));
                gTasks[taskId].func = Task_ClosePokedex;
                PlaySE(SE_PC_OFF);
                break;
            }
        }

        //Exit menu when Start or B is pressed
        if (JOY_NEW(START_BUTTON | B_BUTTON))
        {
            gPokedexView->menuIsOpen = 0;
            gTasks[taskId].func = Task_PokedexMainScreen;
            PlaySE(SE_SELECT);
        }
        else if (JOY_REPT(DPAD_UP) && gPokedexView->menuCursorPos != 0)
        {
            gPokedexView->menuCursorPos--;
            PlaySE(SE_SELECT);
        }
        else if (JOY_REPT(DPAD_DOWN) && gPokedexView->menuCursorPos <= 2)
        {
            gPokedexView->menuCursorPos++;
            PlaySE(SE_SELECT);
        }
    }
}

static void Task_OpenInfoScreenAfterMonMovement(u8 taskId)
{
    if (gSprites[gPokedexView->selectedMonSpriteId].x == 48
     && gSprites[gPokedexView->selectedMonSpriteId].y == 56)
    {
        gPokedexView->currentPageBackup = gPokedexView->currentPage;
        gTasks[taskId].data[0] = LoadInfoScreen(&gPokedexView->pokedexList[gPokedexView->selectedPokemon], gPokedexView->selectedMonSpriteId);
        gTasks[taskId].func = Task_WaitForExitInfoScreen;
    }
}

static void Task_WaitForExitInfoScreen(u8 taskId)
{
    if (gTasks[gTasks[taskId].data[0]].isActive)
    {
        if (gPokedexView->currentPage == 1 && !IsInfoScreenScrolling(gTasks[taskId].data[0]) && TryDoInfoScreenScroll())
            sub_808F284(&gPokedexView->pokedexList[gPokedexView->selectedPokemon], gTasks[taskId].data[0]);
    }
    else
    {
        sLastSelectedPokemon = gPokedexView->selectedPokemon;
        sPokeBallRotation = gPokedexView->pokeBallRotation;
        gTasks[taskId].func = Task_PokedexShowMainScreen;
    }
}

static void Task_WaitForExitSearch(u8 taskId)
{
    bool8 isActive = gTasks[gTasks[taskId].data[0]].isActive;

    if (!isActive)
    {
        if (gPokedexView->screenSwitchState != 0)
        {
            gPokedexView->selectedPokemon = isActive;
            gPokedexView->pokeBallRotation = 0x40;
            gTasks[taskId].func = Task_OpenSearchResults;
        }
        else
        {
            gPokedexView->pokeBallRotation = gPokedexView->pokeBallRotationBackup;
            gPokedexView->selectedPokemon = gPokedexView->selectedPokemonBackup;
            gPokedexView->dexMode = gPokedexView->dexModeBackup;
            if (!IsNationalPokedexEnabled())
                gPokedexView->dexMode = DEX_MODE_HOENN;
            gPokedexView->dexOrder = gPokedexView->dexOrderBackup;
            gTasks[taskId].func = Task_PokedexShowMainScreen;
        }
    }
}

static void Task_ClosePokedex(u8 taskId)
{
    if (!gPaletteFade.active)
    {
        gSaveBlock2.pokedex.mode = gPokedexView->dexMode;
        if (!IsNationalPokedexEnabled())
            gSaveBlock2.pokedex.mode = 0;
        gSaveBlock2.pokedex.order = gPokedexView->dexOrder;
        DestroyTask(taskId);
        SetMainCallback2(c2_exit_to_overworld_1_sub_8080DEC);
        m4aMPlayVolumeControl(&gMPlayInfo_BGM, 0xFFFF, 0x100);
    }
}

static void Task_OpenSearchResults(u8 taskId)
{
    gPokedexView->isSearchResults = TRUE;
    if (LoadPokedexListPage(3))
        gTasks[taskId].func = Task_PokedexResultsScreen;
}

static void Task_PokedexResultsScreen(u8 taskId)
{
    REG_BG0VOFS = gPokedexView->menuY;

    if (gPokedexView->menuY)
    {
        gPokedexView->menuY -= 8;
    }
    else
    {
        if (JOY_NEW(A_BUTTON) && gPokedexView->pokedexList[gPokedexView->selectedPokemon].seen)
        {
            u32 excludedPalettes;

            UpdateSelectedMonSpriteId();
            excludedPalettes = (1 << (gSprites[gPokedexView->selectedMonSpriteId].oam.paletteNum + 16));
            gSprites[gPokedexView->selectedMonSpriteId].callback = SpriteCB_MoveMonForInfoScreen;
            BeginNormalPaletteFade(~excludedPalettes, 0, 0, 16, RGB(0, 0, 0));
            gTasks[taskId].func = Task_OpenSearchResultsInfoScreenAfterMonMovement;
            PlaySE(SE_PIN);
        }
        else if (JOY_NEW(START_BUTTON))
        {
            gPokedexView->menuY = 0;
            gPokedexView->menuIsOpen = 1;
            gPokedexView->menuCursorPos = 0;
            gTasks[taskId].func = Task_PokedexResultsScreenMenu;
            PlaySE(SE_SELECT);
        }
        else if (JOY_NEW(SELECT_BUTTON))
        {
            BeginNormalPaletteFade(0xFFFFFFFF, 0, 0, 16, RGB(0, 0, 0));
            gTasks[taskId].data[0] = LoadSearchMenu();
            gPokedexView->screenSwitchState = 0;
            gTasks[taskId].func = Task_WaitForExitSearch;
            PlaySE(SE_PC_LOGIN);
        }
        else if (JOY_NEW(B_BUTTON))
        {
            BeginNormalPaletteFade(0xFFFFFFFF, 0, 0, 16, RGB(0, 0, 0));
            gTasks[taskId].func = Task_PokedexResultsScreenReturnToMainScreen;
            PlaySE(SE_PC_OFF);
        }
        else
        {
            //Handle D-pad
            gPokedexView->selectedPokemon = TryDoPokedexScroll(gPokedexView->selectedPokemon, 0xE);
            if (gPokedexView->scrollTimer)
                gTasks[taskId].func = Task_WaitForSearchResultsScroll;
        }
    }
}

static void Task_WaitForSearchResultsScroll(u8 taskId)
{
    if (UpdateDexListScroll(gPokedexView->scrollDirection,
            gPokedexView->scrollMonIncrement,
            gPokedexView->maxScrollTimer))
        gTasks[taskId].func = Task_PokedexResultsScreen;
}

static void Task_PokedexResultsScreenMenu(u8 taskId)
{
    REG_BG0VOFS = gPokedexView->menuY;

    if (gPokedexView->menuY != 96)
    {
        gPokedexView->menuY += 8;
    }
    else
    {
        if (JOY_NEW(A_BUTTON))
        {
            switch (gPokedexView->menuCursorPos)
            {
            case 0: //BACK TO LIST
            default:
                gMain.newKeys |= START_BUTTON;
                break;
            case 1: //LIST TOP
                gPokedexView->selectedPokemon = 0;
                gPokedexView->pokeBallRotation = 0x40;
                ClearMonSprites();
                CreateMonSpritesAtPos(gPokedexView->selectedPokemon, 0xE);
                gMain.newKeys |= START_BUTTON;
                break;
            case 2: //LIST BOTTOM
                gPokedexView->selectedPokemon = gPokedexView->pokemonListCount - 1;
                gPokedexView->pokeBallRotation = gPokedexView->pokemonListCount * 16 + 0x30;
                ClearMonSprites();
                CreateMonSpritesAtPos(gPokedexView->selectedPokemon, 0xE);
                gMain.newKeys |= START_BUTTON;
                break;
            case 3: //BACK TO POKEDEX
                BeginNormalPaletteFade(0xFFFFFFFF, 0, 0, 16, RGB(0, 0, 0));
                gTasks[taskId].func = Task_PokedexResultsScreenReturnToMainScreen;
                PlaySE(SE_TRUCK_DOOR);
                break;
            case 4: //CLOSE POKEDEX
                BeginNormalPaletteFade(0xFFFFFFFF, 0, 0, 16, RGB(0, 0, 0));
                gTasks[taskId].func = Task_PokedexResultsScreenExitPokedex;
                PlaySE(SE_PC_OFF);
                break;
            }
        }

        //Exit menu when Start or B is pressed
        if (JOY_NEW(START_BUTTON | B_BUTTON))
        {
            gPokedexView->menuIsOpen = 0;
            gTasks[taskId].func = Task_PokedexResultsScreen;
            PlaySE(SE_SELECT);
        }
        else if (JOY_REPT(DPAD_UP) && gPokedexView->menuCursorPos)
        {
            gPokedexView->menuCursorPos--;
            PlaySE(SE_SELECT);
        }
        else if (JOY_REPT(DPAD_DOWN) && gPokedexView->menuCursorPos <= 3)
        {
            gPokedexView->menuCursorPos++;
            PlaySE(SE_SELECT);
        }
    }
}

static void Task_OpenSearchResultsInfoScreenAfterMonMovement(u8 taskId)
{
    if (gSprites[gPokedexView->selectedMonSpriteId].x == 48
     && gSprites[gPokedexView->selectedMonSpriteId].y == 56)
    {
        gPokedexView->currentPageBackup = gPokedexView->currentPage;
        gTasks[taskId].data[0] = LoadInfoScreen(&gPokedexView->pokedexList[gPokedexView->selectedPokemon], gPokedexView->selectedMonSpriteId);
        gTasks[taskId].func = Task_WaitForExitSearchResultsInfoScreen;
    }
}

static void Task_WaitForExitSearchResultsInfoScreen(u8 taskId)
{
    if (gTasks[gTasks[taskId].data[0]].isActive)
    {
        if (gPokedexView->currentPage == 1 && !IsInfoScreenScrolling(gTasks[taskId].data[0]) && TryDoInfoScreenScroll())
            sub_808F284(&gPokedexView->pokedexList[gPokedexView->selectedPokemon], gTasks[taskId].data[0]);
    }
    else
    {
        gTasks[taskId].func = Task_OpenSearchResults;
    }
}

static void Task_PokedexResultsScreenReturnToMainScreen(u8 taskId)
{
    if (!gPaletteFade.active)
    {
        gPokedexView->pokeBallRotation = gPokedexView->pokeBallRotationBackup;
        gPokedexView->selectedPokemon = gPokedexView->selectedPokemonBackup;
        gPokedexView->dexMode = gPokedexView->dexModeBackup;
        if (!IsNationalPokedexEnabled())
            gPokedexView->dexMode = DEX_MODE_HOENN;
        gPokedexView->dexOrder = gPokedexView->dexOrderBackup;
        gTasks[taskId].func = Task_PokedexShowMainScreen;
    }
}

static void Task_PokedexResultsScreenExitPokedex(u8 taskId)
{
    if (!gPaletteFade.active)
    {
        gPokedexView->pokeBallRotation = gPokedexView->pokeBallRotationBackup;
        gPokedexView->selectedPokemon = gPokedexView->selectedPokemonBackup;
        gPokedexView->dexMode = gPokedexView->dexModeBackup;
        if (!IsNationalPokedexEnabled())
            gPokedexView->dexMode = DEX_MODE_HOENN;
        gPokedexView->dexOrder = gPokedexView->dexOrderBackup;
        gTasks[taskId].func = Task_ClosePokedex;
    }
}

static bool8 LoadPokedexListPage(u8 a)
{
    switch (gMain.state)
    {
    case 0:
    default:
        if (gPaletteFade.active)
            return 0;
        SetVBlankCallback(NULL);
        gPokedexView->currentPage = a;
        ResetOtherVideoRegisters(0);
        REG_BG2VOFS = gPokedexView->initialVOffset;
        LZ77UnCompVram(gPokedexMenu_Gfx, (void *)(VRAM));
#if LEARNER_DEMO
        if (Learner_GetLanguage())
            CpuCopy16(Learner_GetLanguage() == 1 ? gLearnerDexMainTilesRu : gLearnerDexMainTilesDe, (void *)(VRAM), 0x3000);
#endif
        LZ77UnCompVram(gUnknown_08E96738, (void *)(VRAM + 0x6800));
        LZ77UnCompVram(gUnknown_08E9C6DC, (void *)(VRAM + 0x7800));
        DmaClear16(3, VRAM + 0x6000, 0x500);
        if (a == 0)
            LZ77UnCompVram(gPokedexStartMenuMain_Tilemap, (void *)(VRAM + 0x6500));
        else
            LZ77UnCompVram(gPokedexStartMenuSearchResults_Tilemap, (void *)(VRAM + 0x6500));
        ResetPaletteFade();
        if (a == 0)
            gPokedexView->isSearchResults = FALSE;
        else
            gPokedexView->isSearchResults = TRUE;
        LoadPokedexBgPalette();
        gMain.state = 1;
        break;
    case 1:
        ResetSpriteData();
        FreeAllSpritePalettes();
        gReservedSpritePaletteCount = 8;
#if LEARNER_DEMO
        LoadLearnerDexSprites();
#else
        LoadCompressedObjectPic(&sInterfaceSpriteSheet[0]);
#endif
        LoadSpritePalettes(sInterfaceSpritePalette);
        CreateInterfaceSprites(a);
        gMain.state++;
        break;
    case 2:
        Text_LoadWindowTemplate(&gWindowTemplate_81E7048);
        InitMenuWindow(&gWindowTemplate_81E7048);
        LZ77UnCompVram(gUnknown_0839FA7C, (void *)(VRAM + 0xFF80));
        gMain.state++;
        break;
    case 3:
        if (a == 0)
            SortPokedex(gPokedexView->dexMode, gPokedexView->dexOrder);
        CreateMonSpritesAtPos(gPokedexView->selectedPokemon, 0xE);
        gPokedexView->menuIsOpen = 0;
        gPokedexView->menuY = 0;
        gMain.state++;
        break;
    case 4:
        BeginNormalPaletteFade(0xFFFFFFFF, 0, 16, 0, RGB(0, 0, 0));
        SetVBlankCallback(VBlankCB_Pokedex);
        gMain.state++;
        break;
    case 5:
        REG_WININ = 0x3F3F;
        REG_WINOUT = 0x1D3F;
        REG_WIN0H = 0;
        REG_WIN0V = 0;
        REG_WIN1H = 0;
        REG_WIN1V = 0;
        REG_BLDCNT = 0;
        REG_BLDALPHA = 0;
        REG_BLDY = 0;
        REG_BG3CNT = BGCNT_PRIORITY(3) | BGCNT_CHARBASE(0) | BGCNT_SCREENBASE(15) | BGCNT_16COLOR | BGCNT_TXT256x256;
        REG_BG1CNT = BGCNT_PRIORITY(1) | BGCNT_CHARBASE(0) | BGCNT_SCREENBASE(13) | BGCNT_16COLOR | BGCNT_TXT256x256;
        REG_BG0CNT = BGCNT_PRIORITY(0) | BGCNT_CHARBASE(0) | BGCNT_SCREENBASE(12) | BGCNT_16COLOR | BGCNT_TXT256x256;
        REG_DISPCNT = DISPCNT_MODE_0 | DISPCNT_OBJ_1D_MAP | DISPCNT_BG_ALL_ON | DISPCNT_OBJ_ON | DISPCNT_OBJWIN_ON;
        gMain.state++;
        break;
    case 6:
        if (!gPaletteFade.active)
        {
            gMain.state = 0;
            return TRUE;
        }
        break;
    }
    return FALSE;
}

static void LoadPokedexBgPalette(void)
{
    if (gPokedexView->isSearchResults)
        LoadPalette(sPokedexSearchPalette + 1, 1, sizeof(sPokedexSearchPalette) - sizeof(u16));
    else if (!IsNationalPokedexEnabled())
        LoadPalette(gPokedexMenu_Pal + 1, 1, 0xBE);
    else
        LoadPalette(sNationalPokedexPalette + 1, 1, sizeof(sNationalPokedexPalette) - sizeof(u16));
}

static void SortPokedex(u8 dexMode, u8 sortMode)
{
    s16 i, r5, r10;
    u16 vars[3]; //I have no idea why three regular variables are stored in an array, but whatever.

    gPokedexView->pokemonListCount = 0;

    switch (dexMode)
    {
    default:
    case DEX_MODE_HOENN:
        vars[0] = HOENN_DEX_COUNT;
        vars[1] = 1;
        break;
    case DEX_MODE_NATIONAL:
        if (IsNationalPokedexEnabled())
        {
            vars[0] = NATIONAL_DEX_COUNT;
            vars[1] = 0;
        }
        else
        {
            vars[0] = HOENN_DEX_COUNT;
            vars[1] = 1;
        }
        break;
    }

    switch (sortMode)
    {
    case 0:
        if (vars[1])
        {
            for (i = 0; i < vars[0]; i++)
            {
                vars[2] = HoennToNationalOrder(i + 1);
                gPokedexView->pokedexList[i].dexNum = vars[2];
                gPokedexView->pokedexList[i].seen = GetSetPokedexFlag(vars[2], 0);
                gPokedexView->pokedexList[i].owned = GetSetPokedexFlag(vars[2], 1);
                if (gPokedexView->pokedexList[i].seen)
                    gPokedexView->pokemonListCount = i + 1;
            }
        }
        else
        {
            for (i = 0, r5= 0, r10 = 0; i < vars[0]; i++)
            {
                vars[2] = i + 1;
                if (GetSetPokedexFlag(vars[2], 0))
                    r10 = 1;
                if (r10)
                {
                    gPokedexView->pokedexList[r5].dexNum = vars[2];
                    gPokedexView->pokedexList[r5].seen = GetSetPokedexFlag(vars[2], 0);
                    gPokedexView->pokedexList[r5].owned = GetSetPokedexFlag(vars[2], 1);
                    if (gPokedexView->pokedexList[r5].seen)
                        gPokedexView->pokemonListCount = r5 + 1;
                    r5++;
                }
            }
        }
        break;
    case 1:
        for (i = 0; i < POKEMON_SLOTS_NUMBER - 1; i++)
        {
            vars[2] = gPokedexOrder_Alphabetical[i];

            if (NationalToHoennOrder(vars[2]) <= vars[0] && GetSetPokedexFlag(vars[2], 0))
            {
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].dexNum = vars[2];
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].seen = 1;
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].owned = GetSetPokedexFlag(vars[2], 1);
                gPokedexView->pokemonListCount++;
            }
        }
        break;
    case 2:
        for (i = NATIONAL_DEX_COUNT - 1; i >= 0; i--)
        {
            vars[2] = gPokedexOrder_Weight[i];

            if (NationalToHoennOrder(vars[2]) <= vars[0] && GetSetPokedexFlag(vars[2], 1))
            {
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].dexNum = vars[2];
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].seen = 1;
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].owned = 1;
                gPokedexView->pokemonListCount++;
            }
        }
        break;
    case 3:
        for (i = 0; i < NATIONAL_DEX_COUNT; i++)
        {
            vars[2] = gPokedexOrder_Weight[i];

            if (NationalToHoennOrder(vars[2]) <= vars[0] && GetSetPokedexFlag(vars[2], 1))
            {
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].dexNum = vars[2];
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].seen = 1;
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].owned = 1;
                gPokedexView->pokemonListCount++;
            }
        }
        break;
    case 4:
        for (i = NATIONAL_DEX_COUNT - 1; i >=0; i--)
        {
            vars[2] = gPokedexOrder_Height[i];

            if (NationalToHoennOrder(vars[2]) <= vars[0] && GetSetPokedexFlag(vars[2], 1))
            {
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].dexNum = vars[2];
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].seen = 1;
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].owned = 1;
                gPokedexView->pokemonListCount++;
            }
        }
        break;
    case 5:
        for (i = 0; i < NATIONAL_DEX_COUNT; i++)
        {
            vars[2] = gPokedexOrder_Height[i];

            if (NationalToHoennOrder(vars[2]) <= vars[0] && GetSetPokedexFlag(vars[2], 1))
            {
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].dexNum = vars[2];
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].seen = 1;
                gPokedexView->pokedexList[gPokedexView->pokemonListCount].owned = 1;
                gPokedexView->pokemonListCount++;
            }
        }
        break;
    }

    for (i = gPokedexView->pokemonListCount; i < NATIONAL_DEX_COUNT; i++)
    {
        gPokedexView->pokedexList[i].dexNum |= 0xFFFF;
        gPokedexView->pokedexList[i].seen = 0;
        gPokedexView->pokedexList[i].owned = 0;
    }
}

static void CreateMonListEntry(u8 position, u16 b, u16 screenBase)
{
    s16 entryNum;
    u16 i;
    u16 r2;

    switch (position)
    {
    case 0:
    default:
        entryNum = b - 5;
        for (i = 0; i <= 10; i++)
        {
            if (entryNum < 0 || entryNum >= NATIONAL_DEX_COUNT || gPokedexView->pokedexList[entryNum].dexNum == 0xFFFF)
            {
                ClearMonListEntry(0x11, i * 2, screenBase);
            }
            else
            {
                ClearMonListEntry(0x11, i * 2, screenBase);
                if (gPokedexView->pokedexList[entryNum].seen)
                {
                    CreateMonDexNum(entryNum, 0x12, i * 2, screenBase);
                    CreateCaughtBall(gPokedexView->pokedexList[entryNum].owned, 0x11, i * 2, screenBase);
                    CreateMonName(gPokedexView->pokedexList[entryNum].dexNum, 0x17, i * 2);
                }
                else
                {
                    CreateMonDexNum(entryNum, 0x12, i * 2, screenBase);
                    CreateCaughtBall(0, 0x11, i * 2, screenBase);
                    CreateMonName(0, 0x17, i * 2);
                }
            }
            entryNum++;
        }
        break;
    case 1:
        entryNum = b - 5;
        if (entryNum < 0 || entryNum >= NATIONAL_DEX_COUNT || gPokedexView->pokedexList[entryNum].dexNum == 0xFFFF)
        {
            ClearMonListEntry(0x11, gPokedexView->listVOffset * 2, screenBase);
        }
        else
        {
            ClearMonListEntry(0x11, gPokedexView->listVOffset * 2, screenBase);
            if (gPokedexView->pokedexList[entryNum].seen)
            {
                CreateMonDexNum(entryNum, 0x12, gPokedexView->listVOffset * 2, screenBase);
                CreateCaughtBall(gPokedexView->pokedexList[entryNum].owned, 0x11, gPokedexView->listVOffset * 2,
                    screenBase);
                CreateMonName(gPokedexView->pokedexList[entryNum].dexNum, 0x17, gPokedexView->listVOffset * 2);
            }
            else
            {
                CreateMonDexNum(entryNum, 0x12, gPokedexView->listVOffset * 2, screenBase);
                CreateCaughtBall(0, 0x11, gPokedexView->listVOffset * 2, screenBase);
                CreateMonName(0, 0x17, gPokedexView->listVOffset * 2);
            }
        }
        break;
    case 2:
        entryNum = b + 5;
        r2 = gPokedexView->listVOffset + 10;
        if (r2 > 15)
            r2 -= 16;
        if (entryNum < 0 || entryNum >= NATIONAL_DEX_COUNT || gPokedexView->pokedexList[entryNum].dexNum == 0xFFFF)
            ClearMonListEntry(0x11, r2 * 2, screenBase);
        else
        {
            ClearMonListEntry(0x11, r2 * 2, screenBase);
            if (gPokedexView->pokedexList[entryNum].seen)
            {
                CreateMonDexNum(entryNum, 0x12, r2 * 2, screenBase);
                CreateCaughtBall(gPokedexView->pokedexList[entryNum].owned, 0x11, r2 * 2, screenBase);
                CreateMonName(gPokedexView->pokedexList[entryNum].dexNum, 0x17, r2 * 2);
            }
            else
            {
                CreateMonDexNum(entryNum, 0x12, r2 * 2, screenBase);
                CreateCaughtBall(0, 0x11, r2 * 2, screenBase);
                CreateMonName(0, 0x17, r2 * 2);
            }
        }
        break;
    }
}

static void CreateMonDexNum(u16 entryNum, u8 x, u8 y, u16 screenBase)
{
    u8 text[4];
    u16 unk[2];
    u16 r7 = gPokedexView->pokedexList[entryNum].dexNum;

    if (gPokedexView->dexMode == DEX_MODE_HOENN)
        r7 = NationalToHoennOrder(r7);
    unk[0] = 0x3FC;
    unk[1] = 0x3FD;
    text[0] = CHAR_0 + r7 / 100;
    text[1] = CHAR_0 + (r7 % 100) / 10;
    text[2] = CHAR_0 + (r7 % 100) % 10;
    text[3] = EOS;
    *(u16 *)(BG_VRAM + screenBase * 0x800 + y * 0x40 + x * 2) = unk[0];
    *(u16 *)(BG_VRAM + screenBase * 0x800 + (y + 1) * 0x40 + x * 2) = unk[1];
    Menu_PrintText(text, x - 15, y);
}

static void CreateCaughtBall(u16 owned, u8 x, u8 y, u16 screenBase)
{
    u16 unk[2];

    if (owned)
    {
        unk[0] = 0x3FE;
        unk[1] = 0x3FF;
    }
    else
    {
        unk[0] = 0;
        unk[1] = 0;
    }
    *(u16 *)(BG_VRAM + screenBase * 0x800 + y * 0x40 + x * 2) = unk[0];
    *(u16 *)(BG_VRAM + screenBase * 0x800 + (y + 1) * 0x40 + x * 2) = unk[1];
}

static u8 CreateMonName(u16 num, u8 b, u8 c)
{
#if LEARNER_DEMO
    u8 text[40];
#else
    u8 text[POKEMON_NAME_LENGTH + (MODERN ? 1 : 0)];
#endif
    u8 i;
#if LEARNER_DEMO
    const u8 *translated;
#endif

    for (i = 0; i < 10; i++)
        text[i] = CHAR_SPACE;
    text[i] = EOS;

#if LEARNER_DEMO
    translated = LearnerDexSpeciesName(num, NULL);
    if (translated)
    {
        u8 *end = StringCopy(text, translated);

        if (GetStringWidthInMenuWindow(text) > 60)
        {
            u8 *cursor = text;
            u8 *lastFit = text;

            // Reserve room for the ellipsis and keep font controls intact.
            while (cursor < end)
            {
                u8 next;

                if (*cursor == EXT_CTRL_CODE_BEGIN)
                {
                    cursor += 1 + GetExtCtrlCodeLength(cursor[1]);
                    continue;
                }
                cursor++;
                next = *cursor;
                cursor[0] = CHAR_ELLIPSIS;
                cursor[1] = EOS;
                if (GetStringWidthInMenuWindow(text) > 60)
                    break;
                cursor[0] = next;
                cursor[1] = translated[cursor - text + 1];
                lastFit = cursor;
            }
            *lastFit++ = CHAR_ELLIPSIS;
            *lastFit++ = EXT_CTRL_CODE_BEGIN;
            *lastFit++ = 7;
            *lastFit = EOS;
            end = lastFit;
        }
        Menu_PrintTextPixelCoords(text, (b - 0x11) * 8 + 0xFC, c * 8, 0);
        return end - text;
    }
#endif
    num = NationalPokedexNumToSpecies(num);
    switch (num)
    {
    default:
        for (i = 0; gSpeciesNames[num][i] != EOS && i < POKEMON_NAME_LENGTH; i++)
            text[i] = gSpeciesNames[num][i];
        break;
    case 0:
        for (i = 0; i < POKEMON_NAME_LENGTH; i++)
            text[i] = CHAR_HYPHEN;
        break;
    }
    Menu_PrintTextPixelCoords(text, (b - 0x11) * 8 + 0xFC, c * 8, 0);
    return i;
}

static void ClearMonListEntry(u8 x, u8 y, u16 screenBase)
{
    u8 i;

    for (i = 0; i < 12; i++)
    {
        *(u16 *)(BG_VRAM + screenBase * 0x800 + y * 64 + (x + i) * 2) = 0;
        *(u16 *)(BG_VRAM + screenBase * 0x800 + (y + 1) * 64 + (x + i) * 2) = 0;
    }
}

static void CreateMonSpritesAtPos(u16 selectedMon, u16 b)
{
    u8 i;
    u16 unk;
    u8 spriteId;

    for (i = 0; i < 4; i++)
        gPokedexView->monSpriteIds[i] = 0xFFFF;
    gPokedexView->selectedMonSpriteId = 0xFFFF;
    CreateMonListEntry(0, selectedMon, b);
    REG_BG2VOFS = gPokedexView->initialVOffset;

    unk = GetPokemonSpriteToDisplay(selectedMon - 1);
    if (unk != 0xFFFF)
    {
        spriteId = CreatePokedexMonSprite(unk, 0x60, 0x50);
        gSprites[spriteId].callback = SpriteCB_PokedexListMonSprite;
        gSprites[spriteId].data[5] = -32;
    }

    unk = GetPokemonSpriteToDisplay(selectedMon);
    if (unk != 0xFFFF)
    {
        spriteId = CreatePokedexMonSprite(unk, 0x60, 0x50);
        gSprites[spriteId].callback = SpriteCB_PokedexListMonSprite;
        gSprites[spriteId].data[5] = 0;
    }

    unk = GetPokemonSpriteToDisplay(selectedMon + 1);
    if (unk != 0xFFFF)
    {
        spriteId = CreatePokedexMonSprite(unk, 0x60, 0x50);
        gSprites[spriteId].callback = SpriteCB_PokedexListMonSprite;
        gSprites[spriteId].data[5] = 32;
    }

    gPokedexView->listVOffset = 0;
    gPokedexView->listMovingVOffset = 0;
}

static bool8 UpdateDexListScroll(u8 direction, u8 monMoveIncrement, u8 scrollTimerMax)
{
    u16 i;
    u8 foo;

    if (gPokedexView->scrollTimer)
    {
        gPokedexView->scrollTimer--;
        switch (direction)
        {
        case 1:
            for (i = 0; i < 4; i++)
            {
                if (gPokedexView->monSpriteIds[i] != 0xFFFF)
                    gSprites[gPokedexView->monSpriteIds[i]].data[5] += monMoveIncrement;
            }
            foo = 16 * (scrollTimerMax - gPokedexView->scrollTimer) / scrollTimerMax;
            REG_BG2VOFS = gPokedexView->initialVOffset + gPokedexView->listMovingVOffset * 16 - foo;
            gPokedexView->pokeBallRotation -= gPokedexView->pokeBallRotationStep;
            break;
        case 2:
            for (i = 0; i < 4; i++)
            {
                if (gPokedexView->monSpriteIds[i] != 0xFFFF)
                    gSprites[gPokedexView->monSpriteIds[i]].data[5] -= monMoveIncrement;
            }
            foo = 16 * (scrollTimerMax - gPokedexView->scrollTimer) / scrollTimerMax;
            REG_BG2VOFS = gPokedexView->initialVOffset + gPokedexView->listMovingVOffset * 16 + foo;
            gPokedexView->pokeBallRotation += gPokedexView->pokeBallRotationStep;
            break;
        }
        return FALSE;
    }
    else
    {
        REG_BG2VOFS = gPokedexView->initialVOffset + gPokedexView->listVOffset * 16;
        return TRUE;
    }
}

static void CreateScrollingPokemonSprite(u8 direction, u16 selectedMon)
{
    u16 unk;
    u8 spriteId;

    gPokedexView->listMovingVOffset = gPokedexView->listVOffset;
    switch (direction)
    {
    case 1:
        unk = GetPokemonSpriteToDisplay(selectedMon - 1);
        if (unk != 0xFFFF)
        {
            spriteId = CreatePokedexMonSprite(unk, 0x60, 0x50);
            gSprites[spriteId].callback = SpriteCB_PokedexListMonSprite;
            gSprites[spriteId].data[5] = -64;
        }
        if (gPokedexView->listVOffset > 0)
            gPokedexView->listVOffset--;
        else
            gPokedexView->listVOffset = 15;
        break;
    case 2:
        unk = GetPokemonSpriteToDisplay(selectedMon + 1);
        if (unk != 0xFFFF)
        {
            spriteId = CreatePokedexMonSprite(unk, 0x60, 0x50);
            gSprites[spriteId].callback = SpriteCB_PokedexListMonSprite;
            gSprites[spriteId].data[5] = 0x40;
        }
        if (gPokedexView->listVOffset <= 0xE)
            gPokedexView->listVOffset++;
        else
            gPokedexView->listVOffset = 0;
        break;
    }
}

// Ugly, ugly, ugly. I couldn't get it to match otherwise.
static u16 TryDoPokedexScroll(u16 a, u16 b)
{
    u8 r3;
    u8 r5;
    u8 i;
    u16 r6;
    u8 r10 = 0;

    if (!(JOY_HELD(DPAD_UP) && (a > 0)))
    {
        //_0808E4B6
        if (!(JOY_HELD(DPAD_DOWN) && (a < gPokedexView->pokemonListCount - 1)))
        //_0808E4CE
        {
            if (JOY_NEW(DPAD_LEFT) && (a > 0))
            {
                r6 = a;
                //_0808E4E0
                for (i = 0; i < 7; i++)
                    a = GetNextPosition(1, a, 0, gPokedexView->pokemonListCount - 1);
                gPokedexView->pokeBallRotation += 16 * (a - r6);
                ClearMonSprites();
                CreateMonSpritesAtPos(a, 0xE);
                PlaySE(0x6D);
            }
            //_0808E53C
            else if (JOY_NEW(DPAD_RIGHT) && (a < gPokedexView->pokemonListCount - 1))
            {
                r6 = a;
                for (i = 0; i < 7; i++)
                    a = GetNextPosition(0, a, 0, gPokedexView->pokemonListCount - 1);
                gPokedexView->pokeBallRotation += (a - r6) * 16;
                ClearMonSprites();
                CreateMonSpritesAtPos(a, 0xE);
                PlaySE(0x6D);
            }
          _0808E5A2:
            if (r10 == 0)
            {
                gPokedexView->scrollSpeed = 0;
                return a;
            }
        }
        else
        {
            // to _0808E5C4
            r10 = 2;
            a = GetNextPosition(0, a, 0, gPokedexView->pokemonListCount - 1);
            CreateScrollingPokemonSprite(2, a);
            //goto _0808E60E
            CreateMonListEntry(2, a, b);
            PlaySE(0x6C);
            goto _0808E5A2;
        }
    }
    else
    {
        //to _0808E5E4
        r10 = 1;
        a = GetNextPosition(1, a, 0, gPokedexView->pokemonListCount - 1);
        CreateScrollingPokemonSprite(1, a);
        //_0808E60E
        CreateMonListEntry(1, a, b);
        PlaySE(0x6C);
        goto _0808E5A2;
    }
    //_0808E628
    r5 = gUnknown_083A05EC[gPokedexView->scrollSpeed / 4];
    r3 = gUnknown_083A05F1[gPokedexView->scrollSpeed / 4];
    gPokedexView->scrollTimer = r3;
    gPokedexView->maxScrollTimer = r3;
    gPokedexView->scrollMonIncrement = r5;
    gPokedexView->scrollDirection = r10;
    gPokedexView->pokeBallRotationStep = r5 / 2;
    UpdateDexListScroll(gPokedexView->scrollDirection,
        gPokedexView->scrollMonIncrement,
        gPokedexView->maxScrollTimer);
    if (gPokedexView->scrollSpeed <= 0xB)
        gPokedexView->scrollSpeed++;
    return a;
}

static void UpdateSelectedMonSpriteId(void)
{
    u16 i;

    for (i = 0; i < 4; i++)
    {
        u16 spriteId = gPokedexView->monSpriteIds[i];

        if (gSprites[spriteId].x2 == 0 && gSprites[spriteId].y2 == 0 && spriteId != 0xFFFF)
            gPokedexView->selectedMonSpriteId = spriteId;
    }
}

static u8 TryDoInfoScreenScroll(void)
{
    u16 r2;
    u16 r4 = gPokedexView->selectedPokemon;

    if (JOY_NEW(DPAD_UP) && r4)
    {
        r2 = r4;
        while (r2 != 0)
        {
            r2 = GetNextPosition(1, r2, 0, gPokedexView->pokemonListCount - 1);

            if (gPokedexView->pokedexList[r2].seen)
            {
                r4 = r2;
                break;
            }
        }

        if (gPokedexView->selectedPokemon == r4)
            return 0;
        else
        {
            gPokedexView->selectedPokemon = r4;
            gPokedexView->pokeBallRotation -= 16;
            return 1;
        }
    }
    else if (JOY_NEW(DPAD_DOWN) && r4 < gPokedexView->pokemonListCount - 1)
    {
        r2 = r4;
        while (r2 < gPokedexView->pokemonListCount - 1)
        {
            r2 = GetNextPosition(0, r2, 0, gPokedexView->pokemonListCount - 1);

            if (gPokedexView->pokedexList[r2].seen)
            {
                r4 = r2;
                break;
            }
        }

        if (gPokedexView->selectedPokemon == r4)
            return 0;
        else
        {
            gPokedexView->selectedPokemon = r4;
            gPokedexView->pokeBallRotation += 16;
            return 1;
        }
    }
    return 0;
}

static u8 ClearMonSprites(void)
{
    u16 i;

    for (i = 0; i < 4; i++)
    {
        if (gPokedexView->monSpriteIds[i] != 0xFFFF)
        {
            DestroySprite(&gSprites[gPokedexView->monSpriteIds[i]]);
            gPokedexView->monSpriteIds[i] |= 0xFFFF;
        }
    }
    return 0;
}

static u16 GetPokemonSpriteToDisplay(u16 species)
{
    if (species >= NATIONAL_DEX_COUNT || gPokedexView->pokedexList[species].dexNum == 0xFFFF)
        return 0xFFFF;
    else if (gPokedexView->pokedexList[species].seen)
        return gPokedexView->pokedexList[species].dexNum;
    else
        return 0;
}

static u32 CreatePokedexMonSprite(u16 num, s16 x, s16 y)
{
    u8 i;

    for (i = 0; i < 4; i++)
    {
        if (gPokedexView->monSpriteIds[i] == 0xFFFF)
        {
            u8 spriteId = CreateMonSpriteFromNationalDexNumber(num, x, y, i);

            gSprites[spriteId].oam.affineMode = ST_OAM_AFFINE_NORMAL;
            gSprites[spriteId].oam.priority = 3;
            gSprites[spriteId].data[0] = 0;
            gSprites[spriteId].data[1] = i;
            gSprites[spriteId].data[2] = NationalPokedexNumToSpecies(num);
            gPokedexView->monSpriteIds[i] = spriteId;
            return spriteId;
        }
    }
    return 0xFFFF;
}

static void CreateInterfaceSprites(u8 a)
{
    u8 spriteId;
    u16 r5;

    spriteId = CreateSprite(&sScrollArrowSpriteTemplate, 184, 4, 0);
    gSprites[spriteId].data[1] = 0;

    spriteId = CreateSprite(&sScrollArrowSpriteTemplate, 184, 156, 0);
    gSprites[spriteId].data[1] = 1;
    gSprites[spriteId].vFlip = TRUE;

    CreateSprite(&gSpriteTemplate_83A0524, 234, 20, 0);
    CreateSprite(&gSpriteTemplate_83A0554, 16, 138, 0);

    spriteId = CreateSprite(&gSpriteTemplate_83A0554, 48, 138, 0);
    StartSpriteAnim(&gSprites[spriteId], 3);

    spriteId = CreateSprite(&gSpriteTemplate_83A0554, 16, 158, 0);
    StartSpriteAnim(&gSprites[spriteId], 2);
    gSprites[spriteId].data[2] = 0x80;

    spriteId = CreateSprite(&gSpriteTemplate_83A0554, 48, 158, 0);
    StartSpriteAnim(&gSprites[spriteId], 1);

    spriteId = CreateSprite(&gSpriteTemplate_83A056C, 0, 80, 2);
    gSprites[spriteId].oam.affineMode = 1;
    gSprites[spriteId].oam.matrixNum = 30;
    gSprites[spriteId].data[0] = 0x1E;
    gSprites[spriteId].data[1] = 0;

    spriteId = CreateSprite(&gSpriteTemplate_83A056C, 0, 80, 2);
    gSprites[spriteId].oam.affineMode = 1;
    gSprites[spriteId].oam.matrixNum = 31;
    gSprites[spriteId].data[0] = 0x1F;
    gSprites[spriteId].data[1] = 0x80;

    if (a == 0)
    {
        u32 _a;

        CreateSprite(&gSpriteTemplate_83A0584, 32, 40, 1);

        spriteId = CreateSprite(&gSpriteTemplate_83A0584, 32, 72, 1);
        StartSpriteAnim(&gSprites[spriteId], 1);
        _a = 0;

        spriteId = CreateSprite(&gSpriteTemplate_83A059C, 28, 48, 1);
        r5 = gPokedexView->seenCount / 100;
        StartSpriteAnim(&gSprites[spriteId], r5);
        if (r5 != 0)
            _a = 1;
        else
            gSprites[spriteId].invisible = TRUE;

        spriteId = CreateSprite(&gSpriteTemplate_83A059C, 34, 48, 1);
        r5 = (gPokedexView->seenCount % 100) / 10;
        if (r5 != 0 || _a != 0)
            StartSpriteAnim(&gSprites[spriteId], r5);
        else
            gSprites[spriteId].invisible = TRUE;

        spriteId = CreateSprite(&gSpriteTemplate_83A059C, 40, 48, 1);
        r5 = (gPokedexView->seenCount % 100) % 10;
        StartSpriteAnim(&gSprites[spriteId], r5);
        _a = 0;

        spriteId = CreateSprite(&gSpriteTemplate_83A059C, 28, 80, 1);
        r5 = gPokedexView->ownCount / 100;
        StartSpriteAnim(&gSprites[spriteId], r5);
        if (r5 != 0)
            _a = 1;
        else
            gSprites[spriteId].invisible = TRUE;

        spriteId = CreateSprite(&gSpriteTemplate_83A059C, 34, 80, 1);
        r5 = (gPokedexView->ownCount % 100) / 10;
        if (r5 != 0 || _a != 0)
            StartSpriteAnim(&gSprites[spriteId], r5);
        else
            gSprites[spriteId].invisible = TRUE;

        spriteId = CreateSprite(&gSpriteTemplate_83A059C, 40, 80, 1);
        r5 = (gPokedexView->ownCount % 100) % 10;
        StartSpriteAnim(&gSprites[spriteId], r5);

        spriteId = CreateSprite(&gSpriteTemplate_83A05B4, 140, 96, 1);
        gSprites[spriteId].invisible = TRUE;
    }
    else
    {
        spriteId = CreateSprite(&gSpriteTemplate_83A05B4, 140, 80, 1);
        gSprites[spriteId].invisible = TRUE;
    }
}

static void SpriteCB_EndMoveMonForInfoScreen(struct Sprite *sprite)
{
}

static void SpriteCB_SeenOwnInfo(struct Sprite *sprite)
{
    if (gPokedexView->currentPage != 0)
        DestroySprite(sprite);
}

//Move Pokemon into position for description page
static void SpriteCB_MoveMonForInfoScreen(struct Sprite *sprite)
{
    sprite->oam.priority = 0;
    sprite->oam.affineMode = 0;
    sprite->x2 = 0;
    sprite->y2 = 0;
    if (sprite->x != 48 || sprite->y != 56)
    {
        if (sprite->x > 48)
            sprite->x--;
        if (sprite->x < 48)
            sprite->x++;

        if (sprite->y > 56)
            sprite->y--;
        if (sprite->y < 56)
            sprite->y++;
    }
    else
    {
        sprite->callback = SpriteCB_EndMoveMonForInfoScreen;
    }
}

static void SpriteCB_PokedexListMonSprite(struct Sprite *sprite)
{
    u8 data1 = sprite->data[1];

    if (gPokedexView->currentPage != 0 && gPokedexView->currentPage != 3)
    {
        DestroySprite(sprite);
        gPokedexView->monSpriteIds[data1] = 0xFFFF;
    }
    else
    {
        u32 var;

        sprite->y2 = gSineTable[(u8)sprite->data[5]] * 76 / 256;
        var = 0x10000 / gSineTable[sprite->data[5] + 0x40];
        if (var > 0xFFFF)
            var = 0xFFFF;
        SetOamMatrix(sprite->data[1] + 1, 0x100, 0, 0, var);
        sprite->oam.matrixNum = data1 + 1;

        if (sprite->data[5] > -64 && sprite->data[5] < 64)
        {
            sprite->invisible = FALSE;
            sprite->data[0] = 1;
        }
        else
        {
            sprite->invisible = TRUE;
        }

        if ((sprite->data[5] <= -64 || sprite->data[5] >= 64) && sprite->data[0] != 0)
        {
            DestroySprite(sprite);
            gPokedexView->monSpriteIds[data1] = 0xFFFF;
        }
    }
}

static void SpriteCB_Scrollbar(struct Sprite *sprite)
{
    if (gPokedexView->currentPage != 0 && gPokedexView->currentPage != 3)
        DestroySprite(sprite);
    else
        sprite->y2 = gPokedexView->selectedPokemon * 120 / (gPokedexView->pokemonListCount - 1);
}

static void SpriteCB_ScrollArrow(struct Sprite *sprite)
{
    if (gPokedexView->currentPage != 0 && gPokedexView->currentPage != 3)
    {
        DestroySprite(sprite);
    }
    else
    {
        u8 r0;

        if (sprite->data[1] != 0)
        {
            if (gPokedexView->selectedPokemon == gPokedexView->pokemonListCount - 1)
                sprite->invisible = TRUE;
            else
                sprite->invisible = FALSE;
            r0 = sprite->data[2];
        }
        else
        {
            if (gPokedexView->selectedPokemon == 0)
                sprite->invisible = TRUE;
            else
                sprite->invisible = FALSE;
            r0 = sprite->data[2] - 128;
        }
        sprite->y2 = gSineTable[r0] / 64;
        sprite->data[2] = sprite->data[2] + 8;
        if (gPokedexView->menuIsOpen == 0 && gPokedexView->menuY == 0 && sprite->invisible == 0)
            sprite->invisible = FALSE;
        else
            sprite->invisible = TRUE;
    }
}

static void SpriteCB_DexListInterfaceText(struct Sprite *sprite)
{
    if (gPokedexView->currentPage != 0 && gPokedexView->currentPage != 3)
        DestroySprite(sprite);
}

static void SpriteCB_RotatingPokeBall(struct Sprite *sprite)
{
    if (gPokedexView->currentPage != 0 && gPokedexView->currentPage != 3)
    {
        DestroySprite(sprite);
    }
    else
    {
        u8 val;
        s16 r3;
        s16 r0;

        val = gPokedexView->pokeBallRotation + sprite->data[1];
        r3 = gSineTable[val];
        r0 = gSineTable[val + 0x40];
        SetOamMatrix(sprite->data[0], r0, r3, -r3, r0);

        val = gPokedexView->pokeBallRotation + (sprite->data[1] + 0x40);
        r3 = gSineTable[val];
        r0 = gSineTable[val + 0x40];
        sprite->x2 = r0 * 40 / 256;
        sprite->y2 = r3 * 40 / 256;
    }
}

static void SpriteCB_DexListStartMenuCursor(struct Sprite *sprite)
{
    if (gPokedexView->currentPage != 0 && gPokedexView->currentPage != 3)
    {
        DestroySprite(sprite);
    }
    else
    {
        u16 r1 = gPokedexView->currentPage == 0 ? 80 : 96;

        if (gPokedexView->menuIsOpen != 0 && gPokedexView->menuY == r1)
        {
            sprite->invisible = FALSE;
            sprite->y2 = gPokedexView->menuCursorPos * 16;
            sprite->x2 = gSineTable[(u8)sprite->data[2]] / 64;
            sprite->data[2] += 8;
        }
        else
        {
            sprite->invisible = TRUE;
        }
    }
}

static u8 LoadInfoScreen(struct PokedexListItem *item, u8 b)
{
    u8 taskId;

    sPokedexListItem = item;
    taskId = CreateTask(Task_InitPageScreenMultistep, 0);
    gTasks[taskId].data[0] = 0;
    gTasks[taskId].data[1] = 1;
    gTasks[taskId].data[2] = 0;
    gTasks[taskId].data[3] = 0;
    gTasks[taskId].data[4] = b;
    return taskId;
}

static bool8 IsInfoScreenScrolling(u8 taskId)
{
    if (gTasks[taskId].data[0] == 0 && gTasks[taskId].func == Task_PageScreenProcessInput)
        return FALSE;
    else
        return TRUE;
}

static u8 sub_808F284(struct PokedexListItem *item, u8 b)
{
    sPokedexListItem = item;
    gTasks[b].data[0] = 1;
    gTasks[b].data[1] = 0;
    gTasks[b].data[2] = 0;
    gTasks[b].data[3] = 0;
    return b;
}

#if ENGLISH
#define CATEGORY_LEFT (11)
#elif GERMAN
#define CATEGORY_LEFT (16)
#endif

static void Task_InitPageScreenMultistep(u8 taskId)
{
    switch (gMain.state)
    {
    case 0:
    default:
        if (!gPaletteFade.active)
        {
            u16 r2;

            gPokedexView->currentPage = 1;
            gPokedexView->descriptionPageNum = 0;
            gPokedexVBlankCB = gMain.vblankCallback;
            SetVBlankCallback(NULL);
            r2 = 0;
            if (gTasks[taskId].data[1] != 0)
                r2 += 0x1000;
            if (gTasks[taskId].data[2] != 0)
                r2 |= 0x200;
            ResetOtherVideoRegisters(r2);
            gMain.state = 1;
        }
        break;
    case 1:
        LZ77UnCompVram(gPokedexMenu_Gfx, (void *)VRAM);
#if LEARNER_DEMO
        if (Learner_GetLanguage())
            CpuCopy16(Learner_GetLanguage() == 1 ? gLearnerDexMainTilesRu : gLearnerDexMainTilesDe, (void *)VRAM, 0x3000);
#endif
        LZ77UnCompVram(gUnknown_08E96BD4, (void *)(VRAM + 0x7800));
        PrintFootprint(sPokedexListItem->dexNum, 2, 0x3FC);
        gMain.state++;
        break;
    case 2:
        LoadScreenSelectBarMain(0xD);
        HighlightScreenSelectBarItem(gPokedexView->selectedScreen, 0xD);
        LoadPokedexBgPalette();
        gMain.state++;
        break;
    case 3:
        Text_LoadWindowTemplate(&gWindowTemplate_81E7064);
        InitMenuWindow(&gWindowTemplate_81E7064);
        gMain.state++;
        break;
    case 4:
        if (gPokedexView->dexMode == DEX_MODE_HOENN)
            PrintEntryScreenDexNum(NationalToHoennOrder(sPokedexListItem->dexNum), 0xD, 3);
        else
            PrintEntryScreenDexNum(sPokedexListItem->dexNum, 0xD, 3);
        PrintEntryScreenSpeciesName(sPokedexListItem->dexNum, 0x10, 3);
        Menu_PrintText(DexLearnerText(gDexText_UnknownPoke), CATEGORY_LEFT, 5);
#if LEARNER_DEMO
        PrintLearnerDexMeasurements(sPokedexListItem->dexNum, sPokedexListItem->owned);
#else
        Menu_PrintText(gDexText_UnknownHeight, 16, 7);
        Menu_PrintText(gDexText_UnknownWeight, 16, 9);
#endif
        if (sPokedexListItem->owned)
        {
            UnusedPrintMonName(
#if LEARNER_DEMO
                LearnerDexCategory(sPokedexListItem->dexNum, gPokedexEntries[sPokedexListItem->dexNum].categoryName),
#else
                gPokedexEntries[sPokedexListItem->dexNum].categoryName,
#endif
                CATEGORY_LEFT, 5);
#if !LEARNER_DEMO
            sub_8091458(gPokedexEntries[sPokedexListItem->dexNum].height, 16, 7);
            sub_8091564(gPokedexEntries[sPokedexListItem->dexNum].weight, 16, 9);
#endif
            Menu_PrintText(
#if LEARNER_DEMO
                LearnerDexDescription(sPokedexListItem->dexNum, 0, gPokedexEntries[sPokedexListItem->dexNum].descriptionPage1),
#else
                gPokedexEntries[sPokedexListItem->dexNum].descriptionPage1,
#endif
                2, 13);
            sub_80C0DC0(14, 0x3FC);
        }
        else
        {
            Menu_PrintText(gUnknown_083A05F8, 2, 13);
            LoadPalette(gPlttBufferUnfaded + 1, 0x31, 0x1E);
        }
        gMain.state++;
        break;
    case 5:
        if (gTasks[taskId].data[1] == 0)
        {
            gTasks[taskId].data[4] = (u16)CreateMonSpriteFromNationalDexNumber(sPokedexListItem->dexNum, 0x30, 0x38, 0);
            gSprites[gTasks[taskId].data[4]].oam.priority = 0;
        }
        gMain.state++;
        break;
    case 6:
        {
            u32 excludedPalettes = 0;

            if (gTasks[taskId].data[2] != 0)
                excludedPalettes = 0x14;
            if (gTasks[taskId].data[1] != 0)
                excludedPalettes |= (1 << (gSprites[gTasks[taskId].data[4]].oam.paletteNum + 16));
            BeginNormalPaletteFade(~excludedPalettes, 0, 16, 0, RGB(0, 0, 0));
            SetVBlankCallback(gPokedexVBlankCB);
            gMain.state++;
        }
        break;
    case 7:
        REG_BLDCNT = 0;
        REG_BLDALPHA = 0;
        REG_BLDY = 0;
        REG_BG3CNT = BGCNT_PRIORITY(3) | BGCNT_CHARBASE(0) | BGCNT_SCREENBASE(15) | BGCNT_16COLOR | BGCNT_TXT256x256;
        REG_BG1CNT = BGCNT_PRIORITY(0) | BGCNT_CHARBASE(0) | BGCNT_SCREENBASE(13) | BGCNT_16COLOR | BGCNT_TXT256x256;
        REG_DISPCNT = DISPCNT_MODE_0 | DISPCNT_OBJ_1D_MAP | DISPCNT_BG1_ON | DISPCNT_BG2_ON | DISPCNT_BG3_ON | DISPCNT_OBJ_ON;
        gMain.state++;
        break;
    case 8:
        if (!gPaletteFade.active)
        {
            gMain.state++;
            if (gTasks[taskId].data[3] == 0)
            {
                StopCryAndClearCrySongs();
                PlayCry2(NationalPokedexNumToSpecies(sPokedexListItem->dexNum), 0, 0x7D, 0xA);
            }
            else
            {
                gMain.state++;
            }
        }
        break;
    case 9:
        if (!IsCryPlayingOrClearCrySongs())
            gMain.state++;
        break;
    case 10:
        gTasks[taskId].data[0] = 0;
        gTasks[taskId].data[1] = 0;
        gTasks[taskId].data[2] = 1;
        gTasks[taskId].data[3] = 1;
        gTasks[taskId].func = Task_PageScreenProcessInput;
        gMain.state = 0;
        break;
    }
}

static void Task_PageScreenProcessInput(u8 taskId)
{
    if (gTasks[taskId].data[0] != 0)
    {
        BeginNormalPaletteFade(0xFFFFFFFF, 0, 0, 16, RGB(0, 0, 0));
        gTasks[taskId].func = Task_LoadInfoScreenWaitForFade;
        PlaySE(SE_DEX_SCROLL);
        return;
    }
    if (JOY_NEW(B_BUTTON))
    {
        BeginNormalPaletteFade(0xFFFFFFFF, 0, 0, 16, RGB(0, 0, 0));
        gTasks[taskId].func = Task_ClosePageScreen;
        PlaySE(SE_PC_OFF);
        return;
    }
    if (JOY_NEW(A_BUTTON))
    {
        switch (gPokedexView->selectedScreen)
        {
        case PAGE_SCREEN:
            sub_8090C68();
            break;
        case AREA_SCREEN:
            BeginNormalPaletteFade(0xFFFFFFEB, 0, 0, 16, RGB(0, 0, 0));
            gTasks[taskId].func = Task_InitAreaScreenMultistep;
            PlaySE(SE_PIN);
            break;
        case CRY_SCREEN:
            BeginNormalPaletteFade(0xFFFFFFEB, 0, 0, 16, RGB(0, 0, 0));
            gTasks[taskId].func = Task_InitCryScreenMultistep;
            PlaySE(SE_PIN);
            break;
        case SIZE_SCREEN:
            if (!sPokedexListItem->owned)
            {
                PlaySE(SE_FAILURE);
            }
            else
            {
                BeginNormalPaletteFade(0xFFFFFFEB, 0, 0, 16, RGB(0, 0, 0));
                gTasks[taskId].func = Task_InitSizeScreenMultistep;
                PlaySE(SE_PIN);
            }
            break;
        }
        return;
    }
    if ((JOY_NEW(DPAD_LEFT)
     || (JOY_NEW(L_BUTTON) && gSaveBlock2.optionsButtonMode == OPTIONS_BUTTON_MODE_LR))
     && gPokedexView->selectedScreen > 0)
    {
        gPokedexView->selectedScreen--;
        HighlightScreenSelectBarItem(gPokedexView->selectedScreen, 0xD);
        PlaySE(SE_DEX_PAGE);
        return;
    }
    if ((JOY_NEW(DPAD_RIGHT)
     || (JOY_NEW(R_BUTTON) && gSaveBlock2.optionsButtonMode == OPTIONS_BUTTON_MODE_LR))
     && gPokedexView->selectedScreen < 3)
    {
        gPokedexView->selectedScreen++;
        HighlightScreenSelectBarItem(gPokedexView->selectedScreen, 0xD);
        PlaySE(SE_DEX_PAGE);
        return;
    }
}

static void Task_LoadInfoScreenWaitForFade(u8 taskId)
{
    if (!gPaletteFade.active)
        gTasks[taskId].func = Task_InitPageScreenMultistep;
}

static void Task_ClosePageScreen(u8 taskId)
{
    if (!gPaletteFade.active)
        DestroyTask(taskId);
}

static void Task_InitAreaScreenMultistep(u8 taskId)
{
    switch (gMain.state)
    {
    case 0:
    default:
        if (!gPaletteFade.active)
        {
            gPokedexView->currentPage = 5;
            gPokedexVBlankCB = gMain.vblankCallback;
            SetVBlankCallback(NULL);
            ResetOtherVideoRegisters(0x200);
            gPokedexView->selectedScreen = AREA_SCREEN;
            gMain.state = 1;
        }
        break;
    case 1:
        LoadScreenSelectBarSubmenu(0xD);
        sub_8090644(1, 0xD);
        LoadPokedexBgPalette();
        REG_BG1CNT = BGCNT_PRIORITY(0) | BGCNT_CHARBASE(0) | BGCNT_SCREENBASE(13) | BGCNT_16COLOR | BGCNT_TXT256x256;
        gMain.state++;
        break;
    case 2:
        ShowPokedexAreaScreen(NationalPokedexNumToSpecies(sPokedexListItem->dexNum), &gPokedexView->screenSwitchState);
        SetVBlankCallback(gPokedexVBlankCB);
        gPokedexView->screenSwitchState = 0;
        gMain.state = 0;
        gTasks[taskId].func = Task_AreaScreenProcessInput;
        break;
    }
}

static void Task_AreaScreenProcessInput(u8 taskId)
{
    if (gPokedexView->screenSwitchState != 0)
        gTasks[taskId].func = sub_808FA00;
}

static void sub_808FA00(u8 taskId)
{
    if (!gPaletteFade.active)
    {
        switch (gPokedexView->screenSwitchState)
        {
        case 1:
        default:
            gTasks[taskId].func = Task_InitPageScreenMultistep;
            break;
        case 2:
            gTasks[taskId].func = Task_InitCryScreenMultistep;
            break;
        }
    }
}

static void Task_InitCryScreenMultistep(u8 taskId)
{
    switch (gMain.state)
    {
    case 0:
    default:
        if (!gPaletteFade.active)
        {
            m4aMPlayStop(&gMPlayInfo_BGM);
            gPokedexView->currentPage = 6;
            gPokedexVBlankCB = gMain.vblankCallback;
            SetVBlankCallback(NULL);
            ResetOtherVideoRegisters(0x200);
            gPokedexView->selectedScreen = CRY_SCREEN;
            gMain.state = 1;
        }
        break;
    case 1:
        LZ77UnCompVram(gPokedexMenu_Gfx, (void *)VRAM);
#if LEARNER_DEMO
        if (Learner_GetLanguage())
            CpuCopy16(Learner_GetLanguage() == 1 ? gLearnerDexMainTilesRu : gLearnerDexMainTilesDe, (void *)VRAM, 0x3000);
#endif
        LZ77UnCompVram(gUnknown_0839F8A0, (void *)(VRAM + 0x7000));
        gMain.state++;
        break;
    case 2:
        LoadScreenSelectBarSubmenu(0xD);
        sub_8090644(2, 0xD);
        LoadPokedexBgPalette();
        DmaClear16(3, (void *)(VRAM + 0xF800), 0x500);
        gMain.state++;
        break;
    case 3:
        Text_LoadWindowTemplate(&gWindowTemplate_81E702C);
        InitMenuWindow(&gWindowTemplate_81E702C);
        ResetPaletteFade();
        gMain.state++;
        break;
    case 4:
        Menu_PrintText(DexLearnerText(gDexText_CryOf), 10, 4);
        PrintCryScreenSpeciesName(sPokedexListItem->dexNum, 10, 6, 2);
        gMain.state++;
        break;
    case 5:
        gTasks[taskId].data[4] =
            CreateMonSpriteFromNationalDexNumber(sPokedexListItem->dexNum, 0x30, 0x38, 0);
        gSprites[gTasks[taskId].data[4]].oam.priority = 0;
        gDexCryScreenState = 0;
        gMain.state++;
        break;
    case 6:
        {
            struct CryScreenWindow waveformWindow;

            waveformWindow.charBase = 0x4020;
            waveformWindow.screenBase = 0x1F;
            waveformWindow.paletteNo = 8;
            waveformWindow.yPos = 0x1E;
            waveformWindow.xPos = 0xC;
            if (LoadCryWaveformWindow(&waveformWindow, 0) != 0)
            {
                gMain.state++;
                gDexCryScreenState = 0;
            }
        }
        break;
    case 7:
        {
            struct CryScreenWindow sp10;

            sp10.charBase = 0x3000;
            sp10.screenBase = 0xE;
            sp10.paletteNo = 9;
            sp10.xPos = 0x12;
            sp10.yPos = 3;
            if (ShowPokedexCryScreen(&sp10, 1) != 0)
                gMain.state++;
        }
        break;
    case 8:
        BeginNormalPaletteFade(0xFFFFFFEB, 0, 16, 0, RGB(0, 0, 0));
        SetVBlankCallback(gPokedexVBlankCB);
        gMain.state++;
        break;
    case 9:
        REG_BLDCNT = 0;
        REG_BLDALPHA = 0;
        REG_BLDY = 0;
        REG_BG2CNT = BGCNT_PRIORITY(2) | BGCNT_CHARBASE(0) | BGCNT_SCREENBASE(14) | BGCNT_16COLOR | BGCNT_TXT256x256;
        REG_BG0CNT = BGCNT_PRIORITY(3) | BGCNT_CHARBASE(1) | BGCNT_SCREENBASE(31) | BGCNT_16COLOR | BGCNT_TXT256x256;
        REG_BG1CNT = BGCNT_PRIORITY(0) | BGCNT_CHARBASE(0) | BGCNT_SCREENBASE(13) | BGCNT_16COLOR | BGCNT_TXT256x256;
        REG_DISPCNT = DISPCNT_MODE_0 | DISPCNT_OBJ_1D_MAP | DISPCNT_BG_ALL_ON | DISPCNT_OBJ_ON;
        gMain.state++;
        break;
    case 10:
        gPokedexView->screenSwitchState = 0;
        gMain.state = 0;
        gTasks[taskId].func = Task_CryScreenProcessInput;
        break;
    }
}

static void Task_CryScreenProcessInput(u8 taskId)
{
    UpdateCryWaveformWindow(0);

    if (IsCryPlaying())
        LoadPlayArrowPalette(1);
    else
        LoadPlayArrowPalette(0);

    if (JOY_NEW(A_BUTTON))
    {
        LoadPlayArrowPalette(1);
        CryScreenPlayButton(NationalPokedexNumToSpecies(sPokedexListItem->dexNum));
        return;
    }
    else if (!gPaletteFade.active)
    {
        if (JOY_NEW(B_BUTTON))
        {
            BeginNormalPaletteFade(0xFFFFFFEB, 0, 0, 16, RGB(0, 0, 0));
            m4aMPlayContinue(&gMPlayInfo_BGM);
            gPokedexView->screenSwitchState = 1;
            gTasks[taskId].func = Task_SwitchScreensFromCryScreen;
            PlaySE(SE_PC_OFF);
            return;
        }
        if (JOY_NEW(DPAD_LEFT)
         || (JOY_NEW(L_BUTTON) && gSaveBlock2.optionsButtonMode == OPTIONS_BUTTON_MODE_LR))
        {
            BeginNormalPaletteFade(0xFFFFFFEB, 0, 0, 16, RGB(0, 0, 0));
            m4aMPlayContinue(&gMPlayInfo_BGM);
            gPokedexView->screenSwitchState = 2;
            gTasks[taskId].func = Task_SwitchScreensFromCryScreen;
            PlaySE(SE_DEX_PAGE);
            return;
        }
        if (JOY_NEW(DPAD_RIGHT)
         || (JOY_NEW(R_BUTTON) && gSaveBlock2.optionsButtonMode == OPTIONS_BUTTON_MODE_LR))
        {
            if (!sPokedexListItem->owned)
            {
                PlaySE(SE_FAILURE);
            }
            else
            {
                BeginNormalPaletteFade(0xFFFFFFEB, 0, 0, 16, RGB(0, 0, 0));
                m4aMPlayContinue(&gMPlayInfo_BGM);
                gPokedexView->screenSwitchState = 3;
                gTasks[taskId].func = Task_SwitchScreensFromCryScreen;
                PlaySE(SE_DEX_PAGE);
            }
            return;
        }
    }
}

static void Task_SwitchScreensFromCryScreen(u8 taskId)
{
    if (!gPaletteFade.active)
    {
        DestroyCryMeterNeedleSprite();
        switch (gPokedexView->screenSwitchState)
        {
        default:
        case 1:
            gTasks[taskId].func = Task_InitPageScreenMultistep;
            break;
        case 2:
            gTasks[taskId].func = Task_InitAreaScreenMultistep;
            break;
        case 3:
            gTasks[taskId].func = Task_InitSizeScreenMultistep;
            break;
        }
    }
}

static void LoadPlayArrowPalette(u8 cryPlaying)
{
    u16 color;

    if (cryPlaying)
        color = RGB(18, 28, 0);
    else
        color = RGB(15, 21, 0);
    LoadPalette(&color, 0x5D, 2);
}

static void Task_InitSizeScreenMultistep(u8 taskId)
{
    u8 spriteId;

    switch (gMain.state)
    {
    default:
    case 0:
        if (!gPaletteFade.active)
        {
            gPokedexView->currentPage = 7;
            gPokedexVBlankCB = gMain.vblankCallback;
            SetVBlankCallback(NULL);
            ResetOtherVideoRegisters(0x200);
            gPokedexView->selectedScreen = SIZE_SCREEN;
            gMain.state = 1;
        }
        break;
    case 1:
        LZ77UnCompVram(gPokedexMenu_Gfx, (void *)VRAM);
#if LEARNER_DEMO
        if (Learner_GetLanguage())
            CpuCopy16(Learner_GetLanguage() == 1 ? gLearnerDexMainTilesRu : gLearnerDexMainTilesDe, (void *)VRAM, 0x3000);
#endif
        LZ77UnCompVram(gUnknown_0839F988, (void *)(VRAM + 0x7000));
        gMain.state++;
        break;
    case 2:
        LoadScreenSelectBarSubmenu(0xD);
        sub_8090644(3, 0xD);
        LoadPokedexBgPalette();
        gMain.state++;
        break;
    case 3:
        {
            // This only needs to be 25 chars long (31 in German).
            u8 string[40];  //I hope this is the correct size

            Text_LoadWindowTemplate(&gWindowTemplate_81E702C);
            InitMenuWindow(&gWindowTemplate_81E702C);
            string[0] = EOS;
            StringAppend(string, DexLearnerText(gDexText_SizeComparedTo));
            StringAppend(string, gSaveBlock2.playerName);
            MenuPrint_Centered(string, 3, 15, 0xC0);
            gMain.state++;
        }
        break;
    case 4:
        ResetPaletteFade();
        gMain.state++;
        break;
    case 5:
        spriteId = CreateSizeScreenTrainerPic(gSaveBlock2.playerGender, 152, 56, 0);
        gSprites[spriteId].oam.affineMode = 1;
        gSprites[spriteId].oam.matrixNum = 1;
        gSprites[spriteId].oam.priority = 0;
        gSprites[spriteId].y2 = gPokedexEntries[sPokedexListItem->dexNum].trainerOffset;
        SetOamMatrix(1, gPokedexEntries[sPokedexListItem->dexNum].trainerScale, 0, 0, gPokedexEntries[sPokedexListItem->dexNum].trainerScale);
        LoadPalette(sSizeScreenSilhouette_Pal, (gSprites[spriteId].oam.paletteNum + 16) * 16, sizeof(sSizeScreenSilhouette_Pal));
        gMain.state++;
        break;
    case 6:
        spriteId = CreateMonSpriteFromNationalDexNumber(sPokedexListItem->dexNum, 88, 56, 1);
        gSprites[spriteId].oam.affineMode = 1;
        gSprites[spriteId].oam.matrixNum = 2;
        gSprites[spriteId].oam.priority = 0;
        gSprites[spriteId].y2 = gPokedexEntries[sPokedexListItem->dexNum].pokemonOffset;
        SetOamMatrix(2, gPokedexEntries[sPokedexListItem->dexNum].pokemonScale, 0, 0, gPokedexEntries[sPokedexListItem->dexNum].pokemonScale);
        LoadPalette(sSizeScreenSilhouette_Pal, (gSprites[spriteId].oam.paletteNum + 16) * 16, sizeof(sSizeScreenSilhouette_Pal));
        gMain.state++;
        break;
    case 7:
        BeginNormalPaletteFade(0xFFFFFFEB, 0, 16, 0, RGB(0, 0, 0));
        SetVBlankCallback(gPokedexVBlankCB);
        gMain.state++;
        break;
    case 8:
        REG_BLDCNT = 0;
        REG_BLDALPHA = 0;
        REG_BLDY = 0;
        REG_BG2CNT = BGCNT_PRIORITY(3) | BGCNT_CHARBASE(0) | BGCNT_SCREENBASE(14) | BGCNT_16COLOR | BGCNT_TXT256x256;
        REG_DISPCNT = DISPCNT_MODE_0 | DISPCNT_OBJ_1D_MAP | DISPCNT_BG1_ON | DISPCNT_BG2_ON | DISPCNT_BG3_ON | DISPCNT_OBJ_ON;
        gMain.state++;
        break;
    case 9:
        if (!gPaletteFade.active)
        {
            gPokedexView->screenSwitchState = 0;
            gMain.state = 0;
            gTasks[taskId].func = Task_SizeScreenProcessInput;
        }
        break;
    }
}

static void Task_SizeScreenProcessInput(u8 taskId)
{
    if (JOY_NEW(B_BUTTON))
    {
        BeginNormalPaletteFade(0xFFFFFFEB, 0, 0, 16, RGB(0, 0, 0));
        gPokedexView->screenSwitchState = 1;
        gTasks[taskId].func = Task_SwitchScreensFromSizeScreen;
        PlaySE(SE_PC_OFF);
    }
    else if (JOY_NEW(DPAD_LEFT)
     || (JOY_NEW(L_BUTTON) && gSaveBlock2.optionsButtonMode == OPTIONS_BUTTON_MODE_LR))
    {
        BeginNormalPaletteFade(0xFFFFFFEB, 0, 0, 16, RGB(0, 0, 0));
        gPokedexView->screenSwitchState = 2;
        gTasks[taskId].func = Task_SwitchScreensFromSizeScreen;
        PlaySE(SE_DEX_PAGE);
    }
}

static void Task_SwitchScreensFromSizeScreen(u8 taskId)
{
    if (!gPaletteFade.active)
    {
        switch (gPokedexView->screenSwitchState)
        {
        default:
        case 1:
            gTasks[taskId].func = Task_InitPageScreenMultistep;
            break;
        case 2:
            gTasks[taskId].func = Task_InitCryScreenMultistep;
            break;
        }
    }
}

static void LoadScreenSelectBarMain(u16 screenBase)
{
    LZ77UnCompVram(gPokedexScreenSelectBarMain_Tilemap, (void *)(VRAM + screenBase * 0x800));
    DmaClear16(3, (void *)(VRAM + screenBase * 0x800 + 0xC0), 0x440);
}

static void LoadScreenSelectBarSubmenu(u16 screenBase)
{
    LZ77UnCompVram(gPokedexScreenSelectBarSubmenu_Tilemap, (void *)(VRAM + screenBase * 0x800));
    DmaClear16(3, (void *)(VRAM + screenBase * 0x800 + 0xC0), 0x440);
}

#ifdef NONMATCHING
static void HighlightScreenSelectBarItem(u8 a, u16 b)
{
    u8 i;   //r1
    u8 j;   //r3
    u32 r6;
    register u8 r7;

    for (i = 0; i < 4; i++)
    {
        r7 = i * 5 + 1;
        r6 = 0x4000;

        if (i == a)
            r6 = 0x2000;

        for (j = 0; j < 5; j++)
        {
            u32 r0 = b * 0x800 + (r7 + j) * 2;
            u8 *ptr;

            ptr = (void *)VRAM;
            *(u16 *)(ptr + r0) = (*(u16 *)(ptr + r0) & 0xFFF) | r6;
            ptr = (void *)VRAM + 0x40;
            *(u16 *)(ptr + r0) = (*(u16 *)(ptr + r0) & 0xFFF) | r6;
        }
    }
    r6 = 0x4000;
    for (j = 0; j < 5; j++)
    {
        u32 r0 = b * 0x800 + j * 2;
        u8 *ptr;

        ptr = (void *)VRAM + 0x32;
        *(u16 *)(ptr + r0) = (*(u16 *)(ptr + r0) & 0xFFF) | r6;
        ptr = (void *)VRAM + 0x72;
        *(u16 *)(ptr + r0) = (*(u16 *)(ptr + r0) & 0xFFF) | r6;
    }
}
#else
NAKED
static void HighlightScreenSelectBarItem(u8 a, u16 b)
{
    asm(".syntax unified\n\
    push {r4-r7,lr}\n\
    mov r7, r10\n\
    mov r6, r9\n\
    mov r5, r8\n\
    push {r5-r7}\n\
    lsls r0, 24\n\
    lsrs r0, 24\n\
    mov r10, r0\n\
    lsls r1, 16\n\
    lsrs r1, 16\n\
    mov r9, r1\n\
    movs r1, 0\n\
_0809059C:\n\
    lsls r0, r1, 2\n\
    adds r0, r1\n\
    adds r0, 0x1\n\
    lsls r0, 24\n\
    lsrs r7, r0, 24\n\
    movs r6, 0x80\n\
    lsls r6, 7\n\
    cmp r1, r10\n\
    bne _080905B2\n\
    movs r6, 0x80\n\
    lsls r6, 6\n\
_080905B2:\n\
    movs r3, 0\n\
    mov r0, r9\n\
    lsls r0, 11\n\
    mov r12, r0\n\
    adds r1, 0x1\n\
    mov r8, r1\n\
    mov r5, r12\n\
    ldr r4, _08090634 @ =0x00000fff\n\
_080905C2:\n\
    adds r0, r7, r3\n\
    lsls r0, 1\n\
    adds r0, r5, r0\n\
    movs r2, 0xC0\n\
    lsls r2, 19\n\
    adds r1, r0, r2\n\
    ldrh r2, [r1]\n\
    ands r2, r4\n\
    orrs r2, r6\n\
    strh r2, [r1]\n\
    ldr r1, _08090638 @ =0x06000040\n\
    adds r0, r1\n\
    ldrh r2, [r0]\n\
    ands r2, r4\n\
    orrs r2, r6\n\
    strh r2, [r0]\n\
    adds r0, r3, 0x1\n\
    lsls r0, 24\n\
    lsrs r3, r0, 24\n\
    cmp r3, 0x4\n\
    bls _080905C2\n\
    mov r2, r8\n\
    lsls r0, r2, 24\n\
    lsrs r1, r0, 24\n\
    cmp r1, 0x3\n\
    bls _0809059C\n\
    movs r6, 0x80\n\
    lsls r6, 7\n\
    movs r3, 0\n\
    mov r5, r12\n\
    ldr r4, _08090634 @ =0x00000fff\n\
_08090600:\n\
    lsls r0, r3, 1\n\
    adds r0, r5, r0\n\
    ldr r2, _0809063C @ =0x06000032\n\
    adds r1, r0, r2\n\
    ldrh r2, [r1]\n\
    ands r2, r4\n\
    orrs r2, r6\n\
    strh r2, [r1]\n\
    ldr r1, _08090640 @ =0x06000072\n\
    adds r0, r1\n\
    ldrh r2, [r0]\n\
    ands r2, r4\n\
    orrs r2, r6\n\
    strh r2, [r0]\n\
    adds r0, r3, 0x1\n\
    lsls r0, 24\n\
    lsrs r3, r0, 24\n\
    cmp r3, 0x4\n\
    bls _08090600\n\
    pop {r3-r5}\n\
    mov r8, r3\n\
    mov r9, r4\n\
    mov r10, r5\n\
    pop {r4-r7}\n\
    pop {r0}\n\
    bx r0\n\
    .align 2, 0\n\
_08090634: .4byte 0x00000fff\n\
_08090638: .4byte 0x06000040\n\
_0809063C: .4byte 0x06000032\n\
_08090640: .4byte 0x06000072\n\
    .syntax divided\n");
}
#endif

//Nope, can't get this one to match, either.
#ifdef NONMATCHING
static void sub_8090644(u8 a, u16 b)
{
    u8 i;
    u8 j;

    for (i = 0; i < 4; i++)
    {
        u8 r8 = i * 5 + 1;
        u32 r5;

        if (i == a || i == 0)
            r5 = 0x2000;
        else if (a != 0)
            r5 = 0x4000;

        for (j = 0; j < 5; j++)
        {
            u16 (*vramData)[0x400];

            vramData = (u16 (*)[])VRAM;
            vramData[b][r8 + j] = (vramData[b][r8 + j] & 0xFFF) | r5;
            vramData = (u16 (*)[])(VRAM + 0x40);
            vramData[b][r8 + j] = (vramData[b][r8 + j] & 0xFFF) | r5;
        }
    }

    for (j = 0; j < 5; j++)
    {
        u16 (*vramData)[0x400];

        vramData = (u16 (*)[])(VRAM + 0x32);
        vramData[b][j] = (vramData[b][j] & 0xFFF) | 0x4000;
        vramData = (u16 (*)[])(VRAM + 0x72);
        vramData[b][j] = (vramData[b][j] & 0xFFF) | 0x4000;
    }
}
#else
NAKED
static void sub_8090644(u8 a, u16 b)
{
    asm(".syntax unified\n\
    push {r4-r7,lr}\n\
    mov r7, r10\n\
    mov r6, r9\n\
    mov r5, r8\n\
    push {r5-r7}\n\
    lsls r0, 24\n\
    lsrs r0, 24\n\
    mov r10, r0\n\
    lsls r1, 16\n\
    lsrs r1, 16\n\
    mov r9, r1\n\
    movs r1, 0\n\
_0809065C:\n\
    lsls r0, r1, 2\n\
    adds r0, r1\n\
    adds r0, 0x1\n\
    lsls r0, 24\n\
    lsrs r0, 24\n\
    mov r8, r0\n\
    cmp r1, r10\n\
    beq _08090670\n\
    cmp r1, 0\n\
    bne _08090676\n\
_08090670:\n\
    movs r5, 0x80\n\
    lsls r5, 6\n\
    b _0809067A\n\
_08090676:\n\
    movs r5, 0x80\n\
    lsls r5, 7\n\
_0809067A:\n\
    movs r3, 0\n\
    mov r0, r9\n\
    lsls r7, r0, 11\n\
    adds r1, 0x1\n\
    mov r12, r1\n\
    adds r6, r7, 0\n\
    ldr r4, _080906FC @ =0x00000fff\n\
_08090688:\n\
    mov r1, r8\n\
    adds r0, r1, r3\n\
    lsls r0, 1\n\
    adds r0, r6, r0\n\
    movs r2, 0xC0\n\
    lsls r2, 19\n\
    adds r1, r0, r2\n\
    ldrh r2, [r1]\n\
    ands r2, r4\n\
    orrs r2, r5\n\
    strh r2, [r1]\n\
    ldr r1, _08090700 @ =0x06000040\n\
    adds r0, r1\n\
    ldrh r2, [r0]\n\
    ands r2, r4\n\
    orrs r2, r5\n\
    strh r2, [r0]\n\
    adds r0, r3, 0x1\n\
    lsls r0, 24\n\
    lsrs r3, r0, 24\n\
    cmp r3, 0x4\n\
    bls _08090688\n\
    mov r2, r12\n\
    lsls r0, r2, 24\n\
    lsrs r1, r0, 24\n\
    cmp r1, 0x3\n\
    bls _0809065C\n\
    movs r5, 0x80\n\
    lsls r5, 7\n\
    movs r3, 0\n\
    adds r6, r7, 0\n\
    ldr r4, _080906FC @ =0x00000fff\n\
_080906C8:\n\
    lsls r0, r3, 1\n\
    adds r0, r6, r0\n\
    ldr r2, _08090704 @ =0x06000032\n\
    adds r1, r0, r2\n\
    ldrh r2, [r1]\n\
    ands r2, r4\n\
    orrs r2, r5\n\
    strh r2, [r1]\n\
    ldr r1, _08090708 @ =0x06000072\n\
    adds r0, r1\n\
    ldrh r2, [r0]\n\
    ands r2, r4\n\
    orrs r2, r5\n\
    strh r2, [r0]\n\
    adds r0, r3, 0x1\n\
    lsls r0, 24\n\
    lsrs r3, r0, 24\n\
    cmp r3, 0x4\n\
    bls _080906C8\n\
    pop {r3-r5}\n\
    mov r8, r3\n\
    mov r9, r4\n\
    mov r10, r5\n\
    pop {r4-r7}\n\
    pop {r0}\n\
    bx r0\n\
    .align 2, 0\n\
_080906FC: .4byte 0x00000fff\n\
_08090700: .4byte 0x06000040\n\
_08090704: .4byte 0x06000032\n\
_08090708: .4byte 0x06000072\n\
    .syntax divided\n");
}
#endif

u8 sub_809070C(u16 dexNum, u32 b, u32 c)
{
    u8 taskId = CreateTask(sub_8090750, 0);

    gTasks[taskId].data[0] = 0;
    gTasks[taskId].data[1] = dexNum;
    gTasks[taskId].data[12] = b;
    gTasks[taskId].data[13] = b >> 16;
    gTasks[taskId].data[14] = c;
    gTasks[taskId].data[15] = c >> 16;
    return taskId;
}

static void sub_8090750(u8 taskId)
{
    u8 spriteId;
    u16 dexNum = gTasks[taskId].data[1];
    u16 i;

    switch (gTasks[taskId].data[0])
    {
    default:
    case 0:
        if (!gPaletteFade.active)
        {
            gPokedexVBlankCB = gMain.vblankCallback;
            SetVBlankCallback(NULL);
            ResetOtherVideoRegisters(0x100);
            gTasks[taskId].data[0] = 1;
        }
        break;
    case 1:
        LZ77UnCompVram(gPokedexMenu_Gfx, (void *)(VRAM + 0x4000));
#if LEARNER_DEMO
        if (Learner_GetLanguage())
            CpuCopy16(Learner_GetLanguage() == 1 ? gLearnerDexMainTilesRu : gLearnerDexMainTilesDe, (void *)(VRAM + 0x4000), 0x3000);
#endif
        LZ77UnCompVram(gUnknown_08E96BD4, (void *)(VRAM + 0x7800));
        for (i = 0; i < 0x280; i++)
        {
            u16 temp = *(u16 *)(BG_VRAM + 0x7800 + 2 * i);
            temp += 0x2000;
            *(u16 *)(BG_VRAM + 0x7800 + 2 * i) = temp;
        }
        PrintFootprint(gTasks[taskId].data[1], 2, 0x3FC);
        ResetPaletteFade();
        LoadPalette(gPokedexMenu_Pal + 1, 0x21, 0x9E);
        gTasks[taskId].data[0]++;
        break;
    case 2:
        Text_LoadWindowTemplate(&gWindowTemplate_81E7064);
        InitMenuWindow(&gWindowTemplate_81E7064);
        DmaClear16(3, (void *)(VRAM + 0xC000), 0x200);
        gTasks[taskId].data[0]++;
        break;
    case 3:
        MenuPrint_Centered(DexLearnerText(gDexText_RegisterComplete), 2, 0, 0xD0);
        if (!IsNationalPokedexEnabled())
            PrintEntryScreenDexNum(NationalToHoennOrder(dexNum), 13, 3);
        else
            PrintEntryScreenDexNum(dexNum, 13, 3);
        PrintEntryScreenSpeciesName(dexNum, 16, 3);
        Menu_PrintText(DexLearnerText(gDexText_UnknownPoke), CATEGORY_LEFT, 5);
#if LEARNER_DEMO
        PrintLearnerDexMeasurements(dexNum, TRUE);
#else
        Menu_PrintText(gDexText_UnknownHeight, 16, 7);
        Menu_PrintText(gDexText_UnknownWeight, 16, 9);
#endif
        UnusedPrintMonName(
#if LEARNER_DEMO
            LearnerDexCategory(dexNum, gPokedexEntries[dexNum].categoryName),
#else
            gPokedexEntries[dexNum].categoryName,
#endif
            CATEGORY_LEFT, 5);
#if !LEARNER_DEMO
        sub_8091458(gPokedexEntries[dexNum].height, 16, 7);
        sub_8091564(gPokedexEntries[dexNum].weight, 16, 9);
#endif
        Menu_PrintText(
#if LEARNER_DEMO
            LearnerDexDescription(dexNum, 0, gPokedexEntries[dexNum].descriptionPage1),
#else
            gPokedexEntries[dexNum].descriptionPage1,
#endif
            2, 13);
        sub_80C0DC0(14, 0x3FC);
        gTasks[taskId].data[0]++;
        break;
    case 4:
        spriteId = CreateMonSpriteFromNationalDexNumber(dexNum, 0x30, 0x38, 0);
        gSprites[spriteId].oam.priority = 0;
        BeginNormalPaletteFade(0xFFFFFFFF, 0, 16, 0, RGB(0, 0, 0));
        SetVBlankCallback(gPokedexVBlankCB);
        gTasks[taskId].data[3] = spriteId;
        gTasks[taskId].data[0]++;
        break;
    case 5:
        REG_BLDCNT = 0;
        REG_BLDALPHA = 0;
        REG_BLDY = 0;
        REG_BG3CNT = BGCNT_PRIORITY(3) | BGCNT_CHARBASE(1) | BGCNT_SCREENBASE(15) | BGCNT_16COLOR | BGCNT_TXT256x256;
        REG_DISPCNT = DISPCNT_MODE_0 | DISPCNT_OBJ_1D_MAP | DISPCNT_BG2_ON | DISPCNT_BG3_ON | DISPCNT_OBJ_ON;
        gTasks[taskId].data[0]++;
        break;
    case 6:
        if (!gPaletteFade.active)
        {
            PlayCry_Normal(NationalPokedexNumToSpecies(dexNum), 0);
            gTasks[taskId].data[2] = 0;
            gTasks[taskId].data[4] = 0;
            gTasks[taskId].func = sub_8090A3C;
        }
        break;
    }
}

static void sub_8090A3C(u8 taskId)
{
    if (JOY_NEW(B_BUTTON))
    {
        BeginNormalPaletteFade(0xFFFC, 0, 0, 16, RGB(0, 0, 0));
        gSprites[gTasks[taskId].data[3]].callback = sub_8090C28;
        gTasks[taskId].func = sub_8090B8C;
        return;
    }
    else if (JOY_NEW(A_BUTTON))
    {
        if (gTasks[taskId].data[4] == 0)
        {
            u16 r4 = gTasks[taskId].data[1];

            Menu_EraseWindowRect(2, 13, 27, 19);
            Menu_PrintText(
#if LEARNER_DEMO
                LearnerDexDescription(r4, 1, gPokedexEntries[r4].descriptionPage2),
#else
                gPokedexEntries[r4].descriptionPage2,
#endif
                2, 13);
            (*(u16 *)(BG_VRAM + 0x7ACA))++;
            (*(u16 *)(BG_VRAM + 0x7B0A))++;
            gTasks[taskId].data[4] = 1;
            PlaySE(SE_PIN);
        }
        else
        {
            BeginNormalPaletteFade(0xFFFC, 0, 0, 16, RGB(0, 0, 0));
            gSprites[gTasks[taskId].data[3]].callback = sub_8090C28;
            gTasks[taskId].func = sub_8090B8C;
            return;
        }
    }
    gTasks[taskId].data[2]++;
    if (gTasks[taskId].data[2] & 0x10)
        LoadPalette(gPokedexMenu_Pal + 1, 0x51, 14);
    else
        LoadPalette(gPokedexMenu2_Pal + 1, 0x51, 14);
}

static void sub_8090B8C(u8 taskId)
{
    if (!gPaletteFade.active)
    {
        u16 species;
        u32 otId;
        u32 personality;
        u8 paletteNum;
        const u8 *lzPaletteData;

        REG_DISPCNT = DISPCNT_MODE_0 | DISPCNT_OBJ_1D_MAP | DISPCNT_BG0_ON | DISPCNT_BG3_ON | DISPCNT_OBJ_ON;
        CpuCopy16(gBattleTextboxTilemap, (void *)(VRAM + 0xC000), 0x1000);
        ApplyPlayerChosenFrameToBattleMenu();
        species = NationalPokedexNumToSpecies(gTasks[taskId].data[1]);
        otId = ((u16)gTasks[taskId].data[13] << 16) | (u16)gTasks[taskId].data[12];
        personality = ((u16)gTasks[taskId].data[15] << 16) | (u16)gTasks[taskId].data[14];
        paletteNum = gSprites[gTasks[taskId].data[3]].oam.paletteNum;
        lzPaletteData = GetMonSpritePalFromOtIdPersonality(species, otId, personality);
        LoadCompressedPalette(lzPaletteData, 0x100 | paletteNum * 16, 32);
        DestroyTask(taskId);
    }
}

static void sub_8090C28(struct Sprite *sprite)
{
    if (sprite->x < 0x78)
        sprite->x += 2;
    if (sprite->x > 0x78)
        sprite->x -= 2;

    if (sprite->y < 0x50)
        sprite->y += 1;
    if (sprite->y > 0x50)
        sprite->y -= 1;
}

static void sub_8090C68(void)
{
    if (sPokedexListItem->owned)
    {
        if (gPokedexView->descriptionPageNum == 0)
        {
            Menu_EraseWindowRect(2, 13, 27, 19);
            Menu_PrintText(
#if LEARNER_DEMO
                LearnerDexDescription(sPokedexListItem->dexNum, 1, gPokedexEntries[sPokedexListItem->dexNum].descriptionPage2),
#else
                gPokedexEntries[sPokedexListItem->dexNum].descriptionPage2,
#endif
                2, 13);
            gPokedexView->descriptionPageNum = 1;
            (*(u16 *)(BG_VRAM + 0x7ACA))++;
            (*(u16 *)(BG_VRAM + 0x7B0A))++;
            PlaySE(SE_PIN);
        }
        else
        {
            Menu_EraseWindowRect(2, 13, 27, 19);
            Menu_PrintText(
#if LEARNER_DEMO
                LearnerDexDescription(sPokedexListItem->dexNum, 0, gPokedexEntries[sPokedexListItem->dexNum].descriptionPage1),
#else
                gPokedexEntries[sPokedexListItem->dexNum].descriptionPage1,
#endif
                2, 13);
            gPokedexView->descriptionPageNum = 0;
            (*(u16 *)(BG_VRAM + 0x7ACA))--;
            (*(u16 *)(BG_VRAM + 0x7B0A))--;
            PlaySE(SE_PIN);
        }
    }
}

const u8 *GetPokemonCategory(u16 dexNum)
{
    return gPokedexEntries[dexNum].categoryName;
}

u16 GetPokedexHeightWeight(u16 dexNum, u8 data)
{
    switch (data)
    {
    case 0:  // height
        return gPokedexEntries[dexNum].height;
    case 1:  // weight
        return gPokedexEntries[dexNum].weight;
    default:
        return 1;
    }
}

s8 GetSetPokedexFlag(u16 nationalDexNo, u8 caseID)
{
    u8 index;
    u8 bit;
    u8 mask;
    s8 retVal;

    nationalDexNo--;
    index = nationalDexNo / 8;
    bit = nationalDexNo % 8;
    mask = 1 << bit;
    retVal = 0;
    switch (caseID)
    {
    case FLAG_GET_SEEN:
        if (gSaveBlock2.pokedex.seen[index] & mask)
        {
            if ((gSaveBlock2.pokedex.seen[index] & mask) == (gSaveBlock1.dexSeen2[index] & mask)
             && (gSaveBlock2.pokedex.seen[index] & mask) == (gSaveBlock1.dexSeen3[index] & mask))
                retVal = 1;
            else
            {
                gSaveBlock2.pokedex.seen[index] &= ~mask;
                gSaveBlock1.dexSeen2[index] &= ~mask;
                gSaveBlock1.dexSeen3[index] &= ~mask;
                retVal = 0;
            }
        }
        break;
    case FLAG_GET_CAUGHT:
        if (gSaveBlock2.pokedex.owned[index] & mask)
        {
            if ((gSaveBlock2.pokedex.owned[index] & mask) == (gSaveBlock2.pokedex.seen[index] & mask)
             && (gSaveBlock2.pokedex.owned[index] & mask) == (gSaveBlock1.dexSeen2[index] & mask)
             && (gSaveBlock2.pokedex.owned[index] & mask) == (gSaveBlock1.dexSeen3[index] & mask))
                retVal = 1;
            else
            {
                gSaveBlock2.pokedex.owned[index] &= ~mask;
                gSaveBlock2.pokedex.seen[index] &= ~mask;
                gSaveBlock1.dexSeen2[index] &= ~mask;
                gSaveBlock1.dexSeen3[index] &= ~mask;
                retVal = 0;
            }
        }
        break;
    case FLAG_SET_SEEN:
        gSaveBlock2.pokedex.seen[index] |= mask;
        gSaveBlock1.dexSeen2[index] |= mask;
        gSaveBlock1.dexSeen3[index] |= mask;
        break;
    case FLAG_SET_CAUGHT:
        gSaveBlock2.pokedex.owned[index] |= mask;
        break;
    }
    return retVal;
}

u16 GetNationalPokedexCount(u8 caseID)
{
    u16 count = 0;
    u16 i;

    for (i = 0; i < NATIONAL_DEX_COUNT; i++)
    {
        switch (caseID)
        {
        case FLAG_GET_SEEN:
            if (GetSetPokedexFlag(i + 1, FLAG_GET_SEEN))
                count++;
            break;
        case FLAG_GET_CAUGHT:
            if (GetSetPokedexFlag(i + 1, FLAG_GET_CAUGHT))
                count++;
            break;
        }
    }
    return count;
}

u16 GetHoennPokedexCount(u8 caseID)
{
    u16 count = 0;
    u16 i;

    for (i = 0; i < HOENN_DEX_COUNT; i++)
    {
        switch (caseID)
        {
        case FLAG_GET_SEEN:
            if (GetSetPokedexFlag(HoennToNationalOrder(i + 1), FLAG_GET_SEEN))
                count++;
            break;
        case FLAG_GET_CAUGHT:
            if (GetSetPokedexFlag(HoennToNationalOrder(i + 1), FLAG_GET_CAUGHT))
                count++;
            break;
        }
    }
    return count;
}

bool8 CompletedHoennPokedex(void)
{
    u16 i;

    for (i = 0; i < 200; i++)
    {
        if (!GetSetPokedexFlag(HoennToNationalOrder(i + 1), FLAG_GET_CAUGHT))
            return FALSE;
    }
    return TRUE;
}

bool16 CompletedNationalPokedex(void)
{
    u16 i;

    // BUG: This function indexes pokemon checks by 0, but adds
    // 1 before passing to GetSetPokedexFlag. Normally, this is
    // fine, because GetSetPokedexFlag subtracts by 1 to get the
    // array index value, but since the array is 0 indexed
    // starting with Bulbasaur, values passed actually means that
    // dex entries 152 (Chikorita) and 252 (Treecko) are skipped.
    // Because an earlier Hoenn Dex check prevented Treecko from
    // being skippable, it means that Chikorita is not required
    // to obtain the National Diploma. This was fixed in Emerald.
    for (i = 0; i < 150; i++)
    {
        if (GetSetPokedexFlag(i + 1, 1) == 0)
            return FALSE;
    }
    for (i = 152; i < 250; i++)
    {
        if (GetSetPokedexFlag(i + 1, 1) == 0)
            return FALSE;
    }
    for (i = 252; i < 384; i++)
    {
        if (GetSetPokedexFlag(i + 1, 1) == 0)
            return FALSE;
    }
    return TRUE;
}

static void ResetOtherVideoRegisters(u16 a)
{
    if (!(a & 0x100))
    {
        REG_DISPCNT &= 0xFEFF;
        REG_BG0CNT = 0;
        REG_BG0HOFS = 0;
        REG_BG0VOFS = 0;
    }
    if (!(a & 0x200))
    {
        REG_DISPCNT &= 0xFDFF;
        REG_BG1CNT = 0;
        REG_BG1HOFS = 0;
        REG_BG1VOFS = 0;
    }
    if (!(a & 0x400))
    {
        REG_DISPCNT &= 0xFBFF;
        REG_BG2CNT = 0;
        REG_BG2HOFS = 0;
        REG_BG2VOFS = 0;
    }
    if (!(a & 0x800))
    {
        REG_DISPCNT &= 0xF7FF;
        REG_BG3CNT = 0;
        REG_BG3HOFS = 0;
        REG_BG3VOFS = 0;
    }
    if (!(a & 0x1000))
    {
        REG_DISPCNT &= 0xEFFF;
        ResetSpriteData();
        FreeAllSpritePalettes();
        gReservedSpritePaletteCount = 8;
    }
}

static void PrintEntryScreenDexNum(u16 order, u8 b, u8 c)
{
    u8 str[4];

    str[0] = CHAR_0 + order / 100;
    str[1] = CHAR_0 + (order % 100) / 10;
    str[2] = CHAR_0 + (order % 100) % 10;
    str[3] = EOS;
    Menu_PrintText(str, b, c);
}

#if LEARNER_DEMO
const u8 *LearnerDexSpeciesName(u16 dexNum, const u8 *fallback)
{
    switch (dexNum)
    {
    case NATIONAL_DEX_TREECKO: return LEARNER_UI(Learner_GetLanguage(), TreeckoName);
    case NATIONAL_DEX_TORCHIC: return LEARNER_UI(Learner_GetLanguage(), TorchicName);
    case NATIONAL_DEX_MUDKIP: return LEARNER_UI(Learner_GetLanguage(), MudkipName);
    case NATIONAL_DEX_POOCHYENA: return LEARNER_UI(Learner_GetLanguage(), PoochyenaName);
    case NATIONAL_DEX_ZIGZAGOON: return LEARNER_UI(Learner_GetLanguage(), ZigzagoonName);
    case NATIONAL_DEX_WURMPLE: return LEARNER_UI(Learner_GetLanguage(), WurmpleName);
    case NATIONAL_DEX_LOTAD: return LEARNER_UI(Learner_GetLanguage(), LotadName);
    case NATIONAL_DEX_SEEDOT: return LEARNER_UI(Learner_GetLanguage(), SeedotName);
    case NATIONAL_DEX_RALTS: return LEARNER_UI(Learner_GetLanguage(), RaltsName);
    case NATIONAL_DEX_SURSKIT: return LEARNER_UI(Learner_GetLanguage(), SurskitName);
    case NATIONAL_DEX_TAILLOW: return LEARNER_UI(Learner_GetLanguage(), TaillowName);
    case NATIONAL_DEX_WINGULL: return LEARNER_UI(Learner_GetLanguage(), WingullName);
    case NATIONAL_DEX_SHROOMISH: return LEARNER_UI(Learner_GetLanguage(), ShroomishName);
    case NATIONAL_DEX_WHISMUR: return LEARNER_UI(Learner_GetLanguage(), WhismurName);
    case NATIONAL_DEX_SLAKOTH: return LEARNER_UI(Learner_GetLanguage(), SlakothName);
    case NATIONAL_DEX_NINCADA: return LEARNER_UI(Learner_GetLanguage(), NincadaName);
    case NATIONAL_DEX_SKITTY: return LEARNER_UI(Learner_GetLanguage(), SkittyName);
    case NATIONAL_DEX_SABLEYE: return LEARNER_UI(Learner_GetLanguage(), SableyeName);
    case NATIONAL_DEX_ZANGOOSE: return LEARNER_UI(Learner_GetLanguage(), ZangooseName);
    case NATIONAL_DEX_SEVIPER: return LEARNER_UI(Learner_GetLanguage(), SeviperName);
    case NATIONAL_DEX_BARBOACH: return LEARNER_UI(Learner_GetLanguage(), BarboachName);
    case NATIONAL_DEX_CORPHISH: return LEARNER_UI(Learner_GetLanguage(), CorphishName);
    case NATIONAL_DEX_BALTOY: return LEARNER_UI(Learner_GetLanguage(), BaltoyName);
    case NATIONAL_DEX_LILEEP: return LEARNER_UI(Learner_GetLanguage(), LileepName);
    case NATIONAL_DEX_ANORITH: return LEARNER_UI(Learner_GetLanguage(), AnorithName);
    case NATIONAL_DEX_FEEBAS: return LEARNER_UI(Learner_GetLanguage(), FeebasName);
    case NATIONAL_DEX_CASTFORM: return LEARNER_UI(Learner_GetLanguage(), CastformName);
    case NATIONAL_DEX_KECLEON: return LEARNER_UI(Learner_GetLanguage(), KecleonName);
    case NATIONAL_DEX_SHUPPET: return LEARNER_UI(Learner_GetLanguage(), ShuppetName);
    case NATIONAL_DEX_DUSKULL: return LEARNER_UI(Learner_GetLanguage(), DuskullName);
    case NATIONAL_DEX_TROPIUS: return LEARNER_UI(Learner_GetLanguage(), TropiusName);
    case NATIONAL_DEX_CHIMECHO: return LEARNER_UI(Learner_GetLanguage(), ChimechoName);
    case NATIONAL_DEX_ABSOL: return LEARNER_UI(Learner_GetLanguage(), AbsolName);
    case NATIONAL_DEX_WYNAUT: return LEARNER_UI(Learner_GetLanguage(), WynautName);
    case NATIONAL_DEX_SNORUNT: return LEARNER_UI(Learner_GetLanguage(), SnoruntName);
    case NATIONAL_DEX_SPHEAL: return LEARNER_UI(Learner_GetLanguage(), SphealName);
    case NATIONAL_DEX_CLAMPERL: return LEARNER_UI(Learner_GetLanguage(), ClamperlName);
    case NATIONAL_DEX_BAGON: return LEARNER_UI(Learner_GetLanguage(), BagonName);
    case NATIONAL_DEX_MAKUHITA: return LEARNER_UI(Learner_GetLanguage(), MakuhitaName);
    case NATIONAL_DEX_ARON: return LEARNER_UI(Learner_GetLanguage(), AronName);
    case NATIONAL_DEX_MEDITITE: return LEARNER_UI(Learner_GetLanguage(), MedititeName);
    case NATIONAL_DEX_ELECTRIKE: return LEARNER_UI(Learner_GetLanguage(), ElectrikeName);
    case NATIONAL_DEX_PLUSLE: return LEARNER_UI(Learner_GetLanguage(), PlusleName);
    case NATIONAL_DEX_MINUN: return LEARNER_UI(Learner_GetLanguage(), MinunName);
    case NATIONAL_DEX_ROSELIA: return LEARNER_UI(Learner_GetLanguage(), RoseliaName);
    case NATIONAL_DEX_GULPIN: return LEARNER_UI(Learner_GetLanguage(), GulpinName);
    case NATIONAL_DEX_NUMEL: return LEARNER_UI(Learner_GetLanguage(), NumelName);
    case NATIONAL_DEX_SPOINK: return LEARNER_UI(Learner_GetLanguage(), SpoinkName);
    case NATIONAL_DEX_TRAPINCH: return LEARNER_UI(Learner_GetLanguage(), TrapinchName);
    case NATIONAL_DEX_SWABLU: return LEARNER_UI(Learner_GetLanguage(), SwabluName);
    case NATIONAL_DEX_GROVYLE: return LEARNER_UI(Learner_GetLanguage(), GrovyleName);
    case NATIONAL_DEX_SCEPTILE: return LEARNER_UI(Learner_GetLanguage(), SceptileName);
    case NATIONAL_DEX_COMBUSKEN: return LEARNER_UI(Learner_GetLanguage(), CombuskenName);
    case NATIONAL_DEX_BLAZIKEN: return LEARNER_UI(Learner_GetLanguage(), BlazikenName);
    case NATIONAL_DEX_MARSHTOMP: return LEARNER_UI(Learner_GetLanguage(), MarshtompName);
    case NATIONAL_DEX_SWAMPERT: return LEARNER_UI(Learner_GetLanguage(), SwampertName);
    case NATIONAL_DEX_MIGHTYENA: return LEARNER_UI(Learner_GetLanguage(), MightyenaName);
    case NATIONAL_DEX_LINOONE: return LEARNER_UI(Learner_GetLanguage(), LinooneName);
    case NATIONAL_DEX_SILCOON: return LEARNER_UI(Learner_GetLanguage(), SilcoonName);
    case NATIONAL_DEX_BEAUTIFLY: return LEARNER_UI(Learner_GetLanguage(), BeautiflyName);
    case NATIONAL_DEX_CASCOON: return LEARNER_UI(Learner_GetLanguage(), CascoonName);
    case NATIONAL_DEX_DUSTOX: return LEARNER_UI(Learner_GetLanguage(), DustoxName);
    case NATIONAL_DEX_LOMBRE: return LEARNER_UI(Learner_GetLanguage(), LombreName);
    case NATIONAL_DEX_LUDICOLO: return LEARNER_UI(Learner_GetLanguage(), LudicoloName);
    case NATIONAL_DEX_NUZLEAF: return LEARNER_UI(Learner_GetLanguage(), NuzleafName);
    case NATIONAL_DEX_SHIFTRY: return LEARNER_UI(Learner_GetLanguage(), ShiftryName);
    case NATIONAL_DEX_KIRLIA: return LEARNER_UI(Learner_GetLanguage(), KirliaName);
    case NATIONAL_DEX_GARDEVOIR: return LEARNER_UI(Learner_GetLanguage(), GardevoirName);
    case NATIONAL_DEX_MASQUERAIN: return LEARNER_UI(Learner_GetLanguage(), MasquerainName);
    case NATIONAL_DEX_SWELLOW: return LEARNER_UI(Learner_GetLanguage(), SwellowName);
    case NATIONAL_DEX_PELIPPER: return LEARNER_UI(Learner_GetLanguage(), PelipperName);
    case NATIONAL_DEX_BRELOOM: return LEARNER_UI(Learner_GetLanguage(), BreloomName);
    case NATIONAL_DEX_LOUDRED: return LEARNER_UI(Learner_GetLanguage(), LoudredName);
    case NATIONAL_DEX_EXPLOUD: return LEARNER_UI(Learner_GetLanguage(), ExploudName);
    case NATIONAL_DEX_HARIYAMA: return LEARNER_UI(Learner_GetLanguage(), HariyamaName);
    case NATIONAL_DEX_LAIRON: return LEARNER_UI(Learner_GetLanguage(), LaironName);
    case NATIONAL_DEX_AGGRON: return LEARNER_UI(Learner_GetLanguage(), AggronName);
    case NATIONAL_DEX_MEDICHAM: return LEARNER_UI(Learner_GetLanguage(), MedichamName);
    case NATIONAL_DEX_MANECTRIC: return LEARNER_UI(Learner_GetLanguage(), ManectricName);
    case NATIONAL_DEX_SWALOT: return LEARNER_UI(Learner_GetLanguage(), SwalotName);
    case NATIONAL_DEX_CAMERUPT: return LEARNER_UI(Learner_GetLanguage(), CameruptName);
    case NATIONAL_DEX_GRUMPIG: return LEARNER_UI(Learner_GetLanguage(), GrumpigName);
    case NATIONAL_DEX_VIBRAVA: return LEARNER_UI(Learner_GetLanguage(), VibravaName);
    case NATIONAL_DEX_FLYGON: return LEARNER_UI(Learner_GetLanguage(), FlygonName);
    case NATIONAL_DEX_ALTARIA: return LEARNER_UI(Learner_GetLanguage(), AltariaName);
    case NATIONAL_DEX_GLALIE: return LEARNER_UI(Learner_GetLanguage(), GlalieName);
    case NATIONAL_DEX_WALREIN: return LEARNER_UI(Learner_GetLanguage(), WalreinName);
    case NATIONAL_DEX_HUNTAIL: return LEARNER_UI(Learner_GetLanguage(), HuntailName);
    case NATIONAL_DEX_GOREBYSS: return LEARNER_UI(Learner_GetLanguage(), GorebyssName);
    case NATIONAL_DEX_SHELGON: return LEARNER_UI(Learner_GetLanguage(), ShelgonName);
    case NATIONAL_DEX_SALAMENCE: return LEARNER_UI(Learner_GetLanguage(), SalamenceName);
    case NATIONAL_DEX_CRADILY: return LEARNER_UI(Learner_GetLanguage(), CradilyName);
    case NATIONAL_DEX_ARMALDO: return LEARNER_UI(Learner_GetLanguage(), ArmaldoName);
    case NATIONAL_DEX_BANETTE: return LEARNER_UI(Learner_GetLanguage(), BanetteName);
    case NATIONAL_DEX_DUSCLOPS: return LEARNER_UI(Learner_GetLanguage(), DusclopsName);
    case NATIONAL_DEX_METANG: return LEARNER_UI(Learner_GetLanguage(), MetangName);
    case NATIONAL_DEX_METAGROSS: return LEARNER_UI(Learner_GetLanguage(), MetagrossName);
    case NATIONAL_DEX_REGIROCK: return LEARNER_UI(Learner_GetLanguage(), RegirockName);
    case NATIONAL_DEX_REGICE: return LEARNER_UI(Learner_GetLanguage(), RegiceName);
    case NATIONAL_DEX_REGISTEEL: return LEARNER_UI(Learner_GetLanguage(), RegisteelName);
    case NATIONAL_DEX_LATIAS: return LEARNER_UI(Learner_GetLanguage(), LatiasName);
    case NATIONAL_DEX_LATIOS: return LEARNER_UI(Learner_GetLanguage(), LatiosName);
    case NATIONAL_DEX_KYOGRE: return LEARNER_UI(Learner_GetLanguage(), KyogreName);
    case NATIONAL_DEX_RAYQUAZA: return LEARNER_UI(Learner_GetLanguage(), RayquazaName);
    case NATIONAL_DEX_BELDUM: return LEARNER_UI(Learner_GetLanguage(), BeldumName);
    case NATIONAL_DEX_MAWILE: return LEARNER_UI(Learner_GetLanguage(), MawileName);
    case NATIONAL_DEX_TORKOAL: return LEARNER_UI(Learner_GetLanguage(), TorkoalName);
    case NATIONAL_DEX_SPINDA: return LEARNER_UI(Learner_GetLanguage(), SpindaName);
    case NATIONAL_DEX_CACNEA: return LEARNER_UI(Learner_GetLanguage(), CacneaName);
    case NATIONAL_DEX_CACTURNE: return LEARNER_UI(Learner_GetLanguage(), CacturneName);
    case NATIONAL_DEX_LUNATONE: return LEARNER_UI(Learner_GetLanguage(), LunatoneName);
    case NATIONAL_DEX_SOLROCK: return LEARNER_UI(Learner_GetLanguage(), SolrockName);
    case NATIONAL_DEX_GROUDON: return LEARNER_UI(Learner_GetLanguage(), GroudonName);
    case NATIONAL_DEX_JIRACHI: return LEARNER_UI(Learner_GetLanguage(), JirachiName);
    case NATIONAL_DEX_DEOXYS: return LEARNER_UI(Learner_GetLanguage(), DeoxysName);
    case NATIONAL_DEX_VIGOROTH: return LEARNER_UI(Learner_GetLanguage(), VigorothName);
    case NATIONAL_DEX_SLAKING: return LEARNER_UI(Learner_GetLanguage(), SlakingName);
    case NATIONAL_DEX_ABRA: return LEARNER_UI(Learner_GetLanguage(), AbraName);
    case NATIONAL_DEX_KADABRA: return LEARNER_UI(Learner_GetLanguage(), KadabraName);
    case NATIONAL_DEX_ALAKAZAM: return LEARNER_UI(Learner_GetLanguage(), AlakazamName);
    case NATIONAL_DEX_NINJASK: return LEARNER_UI(Learner_GetLanguage(), NinjaskName);
    case NATIONAL_DEX_SHEDINJA: return LEARNER_UI(Learner_GetLanguage(), ShedinjaName);
    case NATIONAL_DEX_GOLDEEN: return LEARNER_UI(Learner_GetLanguage(), GoldeenName);
    case NATIONAL_DEX_SEAKING: return LEARNER_UI(Learner_GetLanguage(), SeakingName);
    case NATIONAL_DEX_MAGIKARP: return LEARNER_UI(Learner_GetLanguage(), MagikarpName);
    case NATIONAL_DEX_GYARADOS: return LEARNER_UI(Learner_GetLanguage(), GyaradosName);
    case NATIONAL_DEX_AZURILL: return LEARNER_UI(Learner_GetLanguage(), AzurillName);
    case NATIONAL_DEX_MARILL: return LEARNER_UI(Learner_GetLanguage(), MarillName);
    case NATIONAL_DEX_AZUMARILL: return LEARNER_UI(Learner_GetLanguage(), AzumarillName);
    case NATIONAL_DEX_GEODUDE: return LEARNER_UI(Learner_GetLanguage(), GeodudeName);
    case NATIONAL_DEX_GRAVELER: return LEARNER_UI(Learner_GetLanguage(), GravelerName);
    case NATIONAL_DEX_GOLEM: return LEARNER_UI(Learner_GetLanguage(), GolemName);
    case NATIONAL_DEX_NOSEPASS: return LEARNER_UI(Learner_GetLanguage(), NosepassName);
    case NATIONAL_DEX_DELCATTY: return LEARNER_UI(Learner_GetLanguage(), DelcattyName);
    case NATIONAL_DEX_ZUBAT: return LEARNER_UI(Learner_GetLanguage(), ZubatName);
    case NATIONAL_DEX_GOLBAT: return LEARNER_UI(Learner_GetLanguage(), GolbatName);
    case NATIONAL_DEX_CROBAT: return LEARNER_UI(Learner_GetLanguage(), CrobatName);
    case NATIONAL_DEX_TENTACOOL: return LEARNER_UI(Learner_GetLanguage(), TentacoolName);
    case NATIONAL_DEX_TENTACRUEL: return LEARNER_UI(Learner_GetLanguage(), TentacruelName);
    case NATIONAL_DEX_MACHOP: return LEARNER_UI(Learner_GetLanguage(), MachopName);
    case NATIONAL_DEX_MACHOKE: return LEARNER_UI(Learner_GetLanguage(), MachokeName);
    case NATIONAL_DEX_MACHAMP: return LEARNER_UI(Learner_GetLanguage(), MachampName);
    case NATIONAL_DEX_MAGNEMITE: return LEARNER_UI(Learner_GetLanguage(), MagnemiteName);
    case NATIONAL_DEX_MAGNETON: return LEARNER_UI(Learner_GetLanguage(), MagnetonName);
    case NATIONAL_DEX_VOLTORB: return LEARNER_UI(Learner_GetLanguage(), VoltorbName);
    case NATIONAL_DEX_ELECTRODE: return LEARNER_UI(Learner_GetLanguage(), ElectrodeName);
    case NATIONAL_DEX_VOLBEAT: return LEARNER_UI(Learner_GetLanguage(), VolbeatName);
    case NATIONAL_DEX_ILLUMISE: return LEARNER_UI(Learner_GetLanguage(), IllumiseName);
    case NATIONAL_DEX_ODDISH: return LEARNER_UI(Learner_GetLanguage(), OddishName);
    case NATIONAL_DEX_GLOOM: return LEARNER_UI(Learner_GetLanguage(), GloomName);
    case NATIONAL_DEX_VILEPLUME: return LEARNER_UI(Learner_GetLanguage(), VileplumeName);
    case NATIONAL_DEX_BELLOSSOM: return LEARNER_UI(Learner_GetLanguage(), BellossomName);
    case NATIONAL_DEX_DODUO: return LEARNER_UI(Learner_GetLanguage(), DoduoName);
    case NATIONAL_DEX_DODRIO: return LEARNER_UI(Learner_GetLanguage(), DodrioName);
    case NATIONAL_DEX_CARVANHA: return LEARNER_UI(Learner_GetLanguage(), CarvanhaName);
    case NATIONAL_DEX_SHARPEDO: return LEARNER_UI(Learner_GetLanguage(), SharpedoName);
    case NATIONAL_DEX_WAILMER: return LEARNER_UI(Learner_GetLanguage(), WailmerName);
    case NATIONAL_DEX_WAILORD: return LEARNER_UI(Learner_GetLanguage(), WailordName);
    case NATIONAL_DEX_SLUGMA: return LEARNER_UI(Learner_GetLanguage(), SlugmaName);
    case NATIONAL_DEX_MAGCARGO: return LEARNER_UI(Learner_GetLanguage(), MagcargoName);
    case NATIONAL_DEX_GRIMER: return LEARNER_UI(Learner_GetLanguage(), GrimerName);
    case NATIONAL_DEX_MUK: return LEARNER_UI(Learner_GetLanguage(), MukName);
    case NATIONAL_DEX_KOFFING: return LEARNER_UI(Learner_GetLanguage(), KoffingName);
    case NATIONAL_DEX_WEEZING: return LEARNER_UI(Learner_GetLanguage(), WeezingName);
    case NATIONAL_DEX_SANDSHREW: return LEARNER_UI(Learner_GetLanguage(), SandshrewName);
    case NATIONAL_DEX_SANDSLASH: return LEARNER_UI(Learner_GetLanguage(), SandslashName);
    case NATIONAL_DEX_SKARMORY: return LEARNER_UI(Learner_GetLanguage(), SkarmoryName);
    case NATIONAL_DEX_WHISCASH: return LEARNER_UI(Learner_GetLanguage(), WhiscashName);
    case NATIONAL_DEX_CRAWDAUNT: return LEARNER_UI(Learner_GetLanguage(), CrawdauntName);
    case NATIONAL_DEX_CLAYDOL: return LEARNER_UI(Learner_GetLanguage(), ClaydolName);
    case NATIONAL_DEX_IGGLYBUFF: return LEARNER_UI(Learner_GetLanguage(), IgglybuffName);
    case NATIONAL_DEX_JIGGLYPUFF: return LEARNER_UI(Learner_GetLanguage(), JigglypuffName);
    case NATIONAL_DEX_WIGGLYTUFF: return LEARNER_UI(Learner_GetLanguage(), WigglytuffName);
    case NATIONAL_DEX_MILOTIC: return LEARNER_UI(Learner_GetLanguage(), MiloticName);
    case NATIONAL_DEX_STARYU: return LEARNER_UI(Learner_GetLanguage(), StaryuName);
    case NATIONAL_DEX_STARMIE: return LEARNER_UI(Learner_GetLanguage(), StarmieName);
    case NATIONAL_DEX_VULPIX: return LEARNER_UI(Learner_GetLanguage(), VulpixName);
    case NATIONAL_DEX_NINETALES: return LEARNER_UI(Learner_GetLanguage(), NinetalesName);
    case NATIONAL_DEX_PICHU: return LEARNER_UI(Learner_GetLanguage(), PichuName);
    case NATIONAL_DEX_PIKACHU: return LEARNER_UI(Learner_GetLanguage(), PikachuName);
    case NATIONAL_DEX_RAICHU: return LEARNER_UI(Learner_GetLanguage(), RaichuName);
    case NATIONAL_DEX_PSYDUCK: return LEARNER_UI(Learner_GetLanguage(), PsyduckName);
    case NATIONAL_DEX_GOLDUCK: return LEARNER_UI(Learner_GetLanguage(), GolduckName);
    case NATIONAL_DEX_WOBBUFFET: return LEARNER_UI(Learner_GetLanguage(), WobbuffetName);
    case NATIONAL_DEX_NATU: return LEARNER_UI(Learner_GetLanguage(), NatuName);
    case NATIONAL_DEX_XATU: return LEARNER_UI(Learner_GetLanguage(), XatuName);
    case NATIONAL_DEX_GIRAFARIG: return LEARNER_UI(Learner_GetLanguage(), GirafarigName);
    case NATIONAL_DEX_PHANPY: return LEARNER_UI(Learner_GetLanguage(), PhanpyName);
    case NATIONAL_DEX_DONPHAN: return LEARNER_UI(Learner_GetLanguage(), DonphanName);
    case NATIONAL_DEX_PINSIR: return LEARNER_UI(Learner_GetLanguage(), PinsirName);
    case NATIONAL_DEX_HERACROSS: return LEARNER_UI(Learner_GetLanguage(), HeracrossName);
    case NATIONAL_DEX_RHYHORN: return LEARNER_UI(Learner_GetLanguage(), RhyhornName);
    case NATIONAL_DEX_RHYDON: return LEARNER_UI(Learner_GetLanguage(), RhydonName);
    case NATIONAL_DEX_SEALEO: return LEARNER_UI(Learner_GetLanguage(), SealeoName);
    case NATIONAL_DEX_RELICANTH: return LEARNER_UI(Learner_GetLanguage(), RelicanthName);
    case NATIONAL_DEX_CORSOLA: return LEARNER_UI(Learner_GetLanguage(), CorsolaName);
    case NATIONAL_DEX_CHINCHOU: return LEARNER_UI(Learner_GetLanguage(), ChinchouName);
    case NATIONAL_DEX_LANTURN: return LEARNER_UI(Learner_GetLanguage(), LanturnName);
    case NATIONAL_DEX_LUVDISC: return LEARNER_UI(Learner_GetLanguage(), LuvdiscName);
    case NATIONAL_DEX_HORSEA: return LEARNER_UI(Learner_GetLanguage(), HorseaName);
    case NATIONAL_DEX_SEADRA: return LEARNER_UI(Learner_GetLanguage(), SeadraName);
    case NATIONAL_DEX_KINGDRA: return LEARNER_UI(Learner_GetLanguage(), KingdraName);
    default:
    {
        extern const u8 *const gLearnerNationalSpeciesNames[NATIONAL_DEX_COUNT + 1][2];
        u8 language = Learner_GetLanguage();

        if (dexNum <= NATIONAL_DEX_COUNT && language >= 1 && language <= 2)
        {
            const u8 *name = gLearnerNationalSpeciesNames[dexNum][language - 1];

            if (name != NULL)
                return name;
        }
        return fallback;
    }
    }
}

static const u8 *LearnerDexCategory(u16 dexNum, const u8 *fallback)
{
    switch (dexNum)
    {
    case NATIONAL_DEX_URSARING: return LEARNER_UI(Learner_GetLanguage(), UrsaringKind);
    case NATIONAL_DEX_SWINUB: return LEARNER_UI(Learner_GetLanguage(), SwinubKind);
    case NATIONAL_DEX_PILOSWINE: return LEARNER_UI(Learner_GetLanguage(), PiloswineKind);
    case NATIONAL_DEX_REMORAID: return LEARNER_UI(Learner_GetLanguage(), RemoraidKind);
    case NATIONAL_DEX_OCTILLERY: return LEARNER_UI(Learner_GetLanguage(), OctilleryKind);
    case NATIONAL_DEX_DELIBIRD: return LEARNER_UI(Learner_GetLanguage(), DelibirdKind);
    case NATIONAL_DEX_MANTINE: return LEARNER_UI(Learner_GetLanguage(), MantineKind);
    case NATIONAL_DEX_HOUNDOUR: return LEARNER_UI(Learner_GetLanguage(), HoundourKind);
    case NATIONAL_DEX_HOUNDOOM: return LEARNER_UI(Learner_GetLanguage(), HoundoomKind);
    case NATIONAL_DEX_PORYGON2: return LEARNER_UI(Learner_GetLanguage(), PorygonTwoKind);
    case NATIONAL_DEX_STANTLER: return LEARNER_UI(Learner_GetLanguage(), StantlerKind);
    case NATIONAL_DEX_SMEARGLE: return LEARNER_UI(Learner_GetLanguage(), SmeargleKind);
    case NATIONAL_DEX_TYROGUE: return LEARNER_UI(Learner_GetLanguage(), TyrogueKind);
    case NATIONAL_DEX_HITMONTOP: return LEARNER_UI(Learner_GetLanguage(), HitmontopKind);
    case NATIONAL_DEX_SMOOCHUM: return LEARNER_UI(Learner_GetLanguage(), SmoochumKind);
    case NATIONAL_DEX_ELEKID: return LEARNER_UI(Learner_GetLanguage(), ElekidKind);
    case NATIONAL_DEX_MAGBY: return LEARNER_UI(Learner_GetLanguage(), MagbyKind);
    case NATIONAL_DEX_MILTANK: return LEARNER_UI(Learner_GetLanguage(), MiltankKind);
    case NATIONAL_DEX_BLISSEY: return LEARNER_UI(Learner_GetLanguage(), BlisseyKind);
    case NATIONAL_DEX_RAIKOU: return LEARNER_UI(Learner_GetLanguage(), RaikouKind);
    case NATIONAL_DEX_ENTEI: return LEARNER_UI(Learner_GetLanguage(), EnteiKind);
    case NATIONAL_DEX_SUICUNE: return LEARNER_UI(Learner_GetLanguage(), SuicuneKind);
    case NATIONAL_DEX_LARVITAR: return LEARNER_UI(Learner_GetLanguage(), LarvitarKind);
    case NATIONAL_DEX_PUPITAR: return LEARNER_UI(Learner_GetLanguage(), PupitarKind);
    case NATIONAL_DEX_TYRANITAR: return LEARNER_UI(Learner_GetLanguage(), TyranitarKind);
    case NATIONAL_DEX_LUGIA: return LEARNER_UI(Learner_GetLanguage(), LugiaKind);
    case NATIONAL_DEX_HO_OH: return LEARNER_UI(Learner_GetLanguage(), HoOhKind);
    case NATIONAL_DEX_CELEBI: return LEARNER_UI(Learner_GetLanguage(), CelebiKind);
    case NATIONAL_DEX_POLITOED: return LEARNER_UI(Learner_GetLanguage(), PolitoedKind);
    case NATIONAL_DEX_HOPPIP: return LEARNER_UI(Learner_GetLanguage(), HoppipKind);
    case NATIONAL_DEX_SKIPLOOM: return LEARNER_UI(Learner_GetLanguage(), SkiploomKind);
    case NATIONAL_DEX_JUMPLUFF: return LEARNER_UI(Learner_GetLanguage(), JumpluffKind);
    case NATIONAL_DEX_AIPOM: return LEARNER_UI(Learner_GetLanguage(), AipomKind);
    case NATIONAL_DEX_SUNKERN: return LEARNER_UI(Learner_GetLanguage(), SunkernKind);
    case NATIONAL_DEX_SUNFLORA: return LEARNER_UI(Learner_GetLanguage(), SunfloraKind);
    case NATIONAL_DEX_YANMA: return LEARNER_UI(Learner_GetLanguage(), YanmaKind);
    case NATIONAL_DEX_WOOPER: return LEARNER_UI(Learner_GetLanguage(), WooperKind);
    case NATIONAL_DEX_QUAGSIRE: return LEARNER_UI(Learner_GetLanguage(), QuagsireKind);
    case NATIONAL_DEX_ESPEON: return LEARNER_UI(Learner_GetLanguage(), EspeonKind);
    case NATIONAL_DEX_UMBREON: return LEARNER_UI(Learner_GetLanguage(), UmbreonKind);
    case NATIONAL_DEX_MURKROW: return LEARNER_UI(Learner_GetLanguage(), MurkrowKind);
    case NATIONAL_DEX_SLOWKING: return LEARNER_UI(Learner_GetLanguage(), SlowkingKind);
    case NATIONAL_DEX_MISDREAVUS: return LEARNER_UI(Learner_GetLanguage(), MisdreavusKind);
    case NATIONAL_DEX_UNOWN: return LEARNER_UI(Learner_GetLanguage(), UnownKind);
    case NATIONAL_DEX_PINECO: return LEARNER_UI(Learner_GetLanguage(), PinecoKind);
    case NATIONAL_DEX_FORRETRESS: return LEARNER_UI(Learner_GetLanguage(), ForretressKind);
    case NATIONAL_DEX_DUNSPARCE: return LEARNER_UI(Learner_GetLanguage(), DunsparceKind);
    case NATIONAL_DEX_GLIGAR: return LEARNER_UI(Learner_GetLanguage(), GligarKind);
    case NATIONAL_DEX_STEELIX: return LEARNER_UI(Learner_GetLanguage(), SteelixKind);
    case NATIONAL_DEX_SNUBBULL: return LEARNER_UI(Learner_GetLanguage(), SnubbullKind);
    case NATIONAL_DEX_GRANBULL: return LEARNER_UI(Learner_GetLanguage(), GranbullKind);
    case NATIONAL_DEX_QWILFISH: return LEARNER_UI(Learner_GetLanguage(), QwilfishKind);
    case NATIONAL_DEX_SCIZOR: return LEARNER_UI(Learner_GetLanguage(), ScizorKind);
    case NATIONAL_DEX_SHUCKLE: return LEARNER_UI(Learner_GetLanguage(), ShuckleKind);
    case NATIONAL_DEX_SNEASEL: return LEARNER_UI(Learner_GetLanguage(), SneaselKind);
    case NATIONAL_DEX_TEDDIURSA: return LEARNER_UI(Learner_GetLanguage(), TeddiursaKind);
    case NATIONAL_DEX_CHIKORITA: return LEARNER_UI(Learner_GetLanguage(), ChikoritaKind);
    case NATIONAL_DEX_BAYLEEF: return LEARNER_UI(Learner_GetLanguage(), BayleefKind);
    case NATIONAL_DEX_MEGANIUM: return LEARNER_UI(Learner_GetLanguage(), MeganiumKind);
    case NATIONAL_DEX_CYNDAQUIL: return LEARNER_UI(Learner_GetLanguage(), CyndaquilKind);
    case NATIONAL_DEX_QUILAVA: return LEARNER_UI(Learner_GetLanguage(), QuilavaKind);
    case NATIONAL_DEX_TYPHLOSION: return LEARNER_UI(Learner_GetLanguage(), TyphlosionKind);
    case NATIONAL_DEX_TOTODILE: return LEARNER_UI(Learner_GetLanguage(), TotodileKind);
    case NATIONAL_DEX_CROCONAW: return LEARNER_UI(Learner_GetLanguage(), CroconawKind);
    case NATIONAL_DEX_FERALIGATR: return LEARNER_UI(Learner_GetLanguage(), FeraligatrKind);
    case NATIONAL_DEX_SENTRET: return LEARNER_UI(Learner_GetLanguage(), SentretKind);
    case NATIONAL_DEX_FURRET: return LEARNER_UI(Learner_GetLanguage(), FurretKind);
    case NATIONAL_DEX_HOOTHOOT: return LEARNER_UI(Learner_GetLanguage(), HoothootKind);
    case NATIONAL_DEX_NOCTOWL: return LEARNER_UI(Learner_GetLanguage(), NoctowlKind);
    case NATIONAL_DEX_LEDYBA: return LEARNER_UI(Learner_GetLanguage(), LedybaKind);
    case NATIONAL_DEX_LEDIAN: return LEARNER_UI(Learner_GetLanguage(), LedianKind);
    case NATIONAL_DEX_SPINARAK: return LEARNER_UI(Learner_GetLanguage(), SpinarakKind);
    case NATIONAL_DEX_ARIADOS: return LEARNER_UI(Learner_GetLanguage(), AriadosKind);
    case NATIONAL_DEX_CLEFFA: return LEARNER_UI(Learner_GetLanguage(), CleffaKind);
    case NATIONAL_DEX_TOGEPI: return LEARNER_UI(Learner_GetLanguage(), TogepiKind);
    case NATIONAL_DEX_TOGETIC: return LEARNER_UI(Learner_GetLanguage(), TogeticKind);
    case NATIONAL_DEX_MAREEP: return LEARNER_UI(Learner_GetLanguage(), MareepKind);
    case NATIONAL_DEX_FLAAFFY: return LEARNER_UI(Learner_GetLanguage(), FlaaffyKind);
    case NATIONAL_DEX_AMPHAROS: return LEARNER_UI(Learner_GetLanguage(), AmpharosKind);
    case NATIONAL_DEX_SUDOWOODO: return LEARNER_UI(Learner_GetLanguage(), SudowoodoKind);
    case NATIONAL_DEX_EXEGGCUTE: return LEARNER_UI(Learner_GetLanguage(), ExeggcuteKind);
    case NATIONAL_DEX_EXEGGUTOR: return LEARNER_UI(Learner_GetLanguage(), ExeggutorKind);
    case NATIONAL_DEX_CUBONE: return LEARNER_UI(Learner_GetLanguage(), CuboneKind);
    case NATIONAL_DEX_MAROWAK: return LEARNER_UI(Learner_GetLanguage(), MarowakKind);
    case NATIONAL_DEX_HITMONLEE: return LEARNER_UI(Learner_GetLanguage(), HitmonleeKind);
    case NATIONAL_DEX_HITMONCHAN: return LEARNER_UI(Learner_GetLanguage(), HitmonchanKind);
    case NATIONAL_DEX_LICKITUNG: return LEARNER_UI(Learner_GetLanguage(), LickitungKind);
    case NATIONAL_DEX_CHANSEY: return LEARNER_UI(Learner_GetLanguage(), ChanseyKind);
    case NATIONAL_DEX_TANGELA: return LEARNER_UI(Learner_GetLanguage(), TangelaKind);
    case NATIONAL_DEX_KANGASKHAN: return LEARNER_UI(Learner_GetLanguage(), KangaskhanKind);
    case NATIONAL_DEX_MR_MIME: return LEARNER_UI(Learner_GetLanguage(), MrMimeKind);
    case NATIONAL_DEX_SCYTHER: return LEARNER_UI(Learner_GetLanguage(), ScytherKind);
    case NATIONAL_DEX_JYNX: return LEARNER_UI(Learner_GetLanguage(), JynxKind);
    case NATIONAL_DEX_ELECTABUZZ: return LEARNER_UI(Learner_GetLanguage(), ElectabuzzKind);
    case NATIONAL_DEX_MAGMAR: return LEARNER_UI(Learner_GetLanguage(), MagmarKind);
    case NATIONAL_DEX_TAUROS: return LEARNER_UI(Learner_GetLanguage(), TaurosKind);
    case NATIONAL_DEX_LAPRAS: return LEARNER_UI(Learner_GetLanguage(), LaprasKind);
    case NATIONAL_DEX_DITTO: return LEARNER_UI(Learner_GetLanguage(), DittoKind);
    case NATIONAL_DEX_EEVEE: return LEARNER_UI(Learner_GetLanguage(), EeveeKind);
    case NATIONAL_DEX_VAPOREON: return LEARNER_UI(Learner_GetLanguage(), VaporeonKind);
    case NATIONAL_DEX_JOLTEON: return LEARNER_UI(Learner_GetLanguage(), JolteonKind);
    case NATIONAL_DEX_FLAREON: return LEARNER_UI(Learner_GetLanguage(), FlareonKind);
    case NATIONAL_DEX_PORYGON: return LEARNER_UI(Learner_GetLanguage(), PorygonKind);
    case NATIONAL_DEX_OMANYTE: return LEARNER_UI(Learner_GetLanguage(), OmanyteKind);
    case NATIONAL_DEX_OMASTAR: return LEARNER_UI(Learner_GetLanguage(), OmastarKind);
    case NATIONAL_DEX_KABUTO: return LEARNER_UI(Learner_GetLanguage(), KabutoKind);
    case NATIONAL_DEX_KABUTOPS: return LEARNER_UI(Learner_GetLanguage(), KabutopsKind);
    case NATIONAL_DEX_AERODACTYL: return LEARNER_UI(Learner_GetLanguage(), AerodactylKind);
    case NATIONAL_DEX_SNORLAX: return LEARNER_UI(Learner_GetLanguage(), SnorlaxKind);
    case NATIONAL_DEX_ARTICUNO: return LEARNER_UI(Learner_GetLanguage(), ArticunoKind);
    case NATIONAL_DEX_ZAPDOS: return LEARNER_UI(Learner_GetLanguage(), ZapdosKind);
    case NATIONAL_DEX_MOLTRES: return LEARNER_UI(Learner_GetLanguage(), MoltresKind);
    case NATIONAL_DEX_DRATINI: return LEARNER_UI(Learner_GetLanguage(), DratiniKind);
    case NATIONAL_DEX_DRAGONAIR: return LEARNER_UI(Learner_GetLanguage(), DragonairKind);
    case NATIONAL_DEX_DRAGONITE: return LEARNER_UI(Learner_GetLanguage(), DragoniteKind);
    case NATIONAL_DEX_MEWTWO: return LEARNER_UI(Learner_GetLanguage(), MewtwoKind);
    case NATIONAL_DEX_MEW: return LEARNER_UI(Learner_GetLanguage(), MewKind);
    case NATIONAL_DEX_NIDORAN_F: return LEARNER_UI(Learner_GetLanguage(), NidoranFKind);
    case NATIONAL_DEX_NIDORINA: return LEARNER_UI(Learner_GetLanguage(), NidorinaKind);
    case NATIONAL_DEX_NIDOQUEEN: return LEARNER_UI(Learner_GetLanguage(), NidoqueenKind);
    case NATIONAL_DEX_NIDORAN_M: return LEARNER_UI(Learner_GetLanguage(), NidoranMKind);
    case NATIONAL_DEX_NIDORINO: return LEARNER_UI(Learner_GetLanguage(), NidorinoKind);
    case NATIONAL_DEX_NIDOKING: return LEARNER_UI(Learner_GetLanguage(), NidokingKind);
    case NATIONAL_DEX_PONYTA: return LEARNER_UI(Learner_GetLanguage(), PonytaKind);
    case NATIONAL_DEX_RAPIDASH: return LEARNER_UI(Learner_GetLanguage(), RapidashKind);
    case NATIONAL_DEX_SLOWPOKE: return LEARNER_UI(Learner_GetLanguage(), SlowpokeKind);
    case NATIONAL_DEX_SLOWBRO: return LEARNER_UI(Learner_GetLanguage(), SlowbroKind);
    case NATIONAL_DEX_FARFETCHD: return LEARNER_UI(Learner_GetLanguage(), FarfetchdKind);
    case NATIONAL_DEX_SEEL: return LEARNER_UI(Learner_GetLanguage(), SeelKind);
    case NATIONAL_DEX_DEWGONG: return LEARNER_UI(Learner_GetLanguage(), DewgongKind);
    case NATIONAL_DEX_SHELLDER: return LEARNER_UI(Learner_GetLanguage(), ShellderKind);
    case NATIONAL_DEX_CLOYSTER: return LEARNER_UI(Learner_GetLanguage(), CloysterKind);
    case NATIONAL_DEX_GASTLY: return LEARNER_UI(Learner_GetLanguage(), GastlyKind);
    case NATIONAL_DEX_HAUNTER: return LEARNER_UI(Learner_GetLanguage(), HaunterKind);
    case NATIONAL_DEX_GENGAR: return LEARNER_UI(Learner_GetLanguage(), GengarKind);
    case NATIONAL_DEX_ONIX: return LEARNER_UI(Learner_GetLanguage(), OnixKind);
    case NATIONAL_DEX_DROWZEE: return LEARNER_UI(Learner_GetLanguage(), DrowzeeKind);
    case NATIONAL_DEX_HYPNO: return LEARNER_UI(Learner_GetLanguage(), HypnoKind);
    case NATIONAL_DEX_KRABBY: return LEARNER_UI(Learner_GetLanguage(), KrabbyKind);
    case NATIONAL_DEX_KINGLER: return LEARNER_UI(Learner_GetLanguage(), KinglerKind);
    case NATIONAL_DEX_CLEFAIRY: return LEARNER_UI(Learner_GetLanguage(), ClefairyKind);
    case NATIONAL_DEX_CLEFABLE: return LEARNER_UI(Learner_GetLanguage(), ClefableKind);
    case NATIONAL_DEX_PARAS: return LEARNER_UI(Learner_GetLanguage(), ParasKind);
    case NATIONAL_DEX_PARASECT: return LEARNER_UI(Learner_GetLanguage(), ParasectKind);
    case NATIONAL_DEX_VENONAT: return LEARNER_UI(Learner_GetLanguage(), VenonatKind);
    case NATIONAL_DEX_VENOMOTH: return LEARNER_UI(Learner_GetLanguage(), VenomothKind);
    case NATIONAL_DEX_DIGLETT: return LEARNER_UI(Learner_GetLanguage(), DiglettKind);
    case NATIONAL_DEX_DUGTRIO: return LEARNER_UI(Learner_GetLanguage(), DugtrioKind);
    case NATIONAL_DEX_MEOWTH: return LEARNER_UI(Learner_GetLanguage(), MeowthKind);
    case NATIONAL_DEX_PERSIAN: return LEARNER_UI(Learner_GetLanguage(), PersianKind);
    case NATIONAL_DEX_MANKEY: return LEARNER_UI(Learner_GetLanguage(), MankeyKind);
    case NATIONAL_DEX_PRIMEAPE: return LEARNER_UI(Learner_GetLanguage(), PrimeapeKind);
    case NATIONAL_DEX_GROWLITHE: return LEARNER_UI(Learner_GetLanguage(), GrowlitheKind);
    case NATIONAL_DEX_ARCANINE: return LEARNER_UI(Learner_GetLanguage(), ArcanineKind);
    case NATIONAL_DEX_POLIWAG: return LEARNER_UI(Learner_GetLanguage(), PoliwagKind);
    case NATIONAL_DEX_POLIWHIRL: return LEARNER_UI(Learner_GetLanguage(), PoliwhirlKind);
    case NATIONAL_DEX_POLIWRATH: return LEARNER_UI(Learner_GetLanguage(), PoliwrathKind);
    case NATIONAL_DEX_BELLSPROUT: return LEARNER_UI(Learner_GetLanguage(), BellsproutKind);
    case NATIONAL_DEX_WEEPINBELL: return LEARNER_UI(Learner_GetLanguage(), WeepinbellKind);
    case NATIONAL_DEX_VICTREEBEL: return LEARNER_UI(Learner_GetLanguage(), VictreebelKind);
    case NATIONAL_DEX_CATERPIE: return LEARNER_UI(Learner_GetLanguage(), CaterpieKind);
    case NATIONAL_DEX_METAPOD: return LEARNER_UI(Learner_GetLanguage(), MetapodKind);
    case NATIONAL_DEX_BUTTERFREE: return LEARNER_UI(Learner_GetLanguage(), ButterfreeKind);
    case NATIONAL_DEX_WEEDLE: return LEARNER_UI(Learner_GetLanguage(), WeedleKind);
    case NATIONAL_DEX_KAKUNA: return LEARNER_UI(Learner_GetLanguage(), KakunaKind);
    case NATIONAL_DEX_BEEDRILL: return LEARNER_UI(Learner_GetLanguage(), BeedrillKind);
    case NATIONAL_DEX_PIDGEY: return LEARNER_UI(Learner_GetLanguage(), PidgeyKind);
    case NATIONAL_DEX_PIDGEOTTO: return LEARNER_UI(Learner_GetLanguage(), PidgeottoKind);
    case NATIONAL_DEX_PIDGEOT: return LEARNER_UI(Learner_GetLanguage(), PidgeotKind);
    case NATIONAL_DEX_RATTATA: return LEARNER_UI(Learner_GetLanguage(), RattataKind);
    case NATIONAL_DEX_RATICATE: return LEARNER_UI(Learner_GetLanguage(), RaticateKind);
    case NATIONAL_DEX_SPEAROW: return LEARNER_UI(Learner_GetLanguage(), SpearowKind);
    case NATIONAL_DEX_FEAROW: return LEARNER_UI(Learner_GetLanguage(), FearowKind);
    case NATIONAL_DEX_EKANS: return LEARNER_UI(Learner_GetLanguage(), EkansKind);
    case NATIONAL_DEX_ARBOK: return LEARNER_UI(Learner_GetLanguage(), ArbokKind);
    case NATIONAL_DEX_BULBASAUR: return LEARNER_UI(Learner_GetLanguage(), BulbasaurKind);
    case NATIONAL_DEX_IVYSAUR: return LEARNER_UI(Learner_GetLanguage(), IvysaurKind);
    case NATIONAL_DEX_VENUSAUR: return LEARNER_UI(Learner_GetLanguage(), VenusaurKind);
    case NATIONAL_DEX_CHARMANDER: return LEARNER_UI(Learner_GetLanguage(), CharmanderKind);
    case NATIONAL_DEX_CHARMELEON: return LEARNER_UI(Learner_GetLanguage(), CharmeleonKind);
    case NATIONAL_DEX_CHARIZARD: return LEARNER_UI(Learner_GetLanguage(), CharizardKind);
    case NATIONAL_DEX_SQUIRTLE: return LEARNER_UI(Learner_GetLanguage(), SquirtleKind);
    case NATIONAL_DEX_WARTORTLE: return LEARNER_UI(Learner_GetLanguage(), WartortleKind);
    case NATIONAL_DEX_BLASTOISE: return LEARNER_UI(Learner_GetLanguage(), BlastoiseKind);
    case NATIONAL_DEX_TREECKO: return LEARNER_UI(Learner_GetLanguage(), TreeckoKind);
    case NATIONAL_DEX_TORCHIC: return LEARNER_UI(Learner_GetLanguage(), TorchicKind);
    case NATIONAL_DEX_MUDKIP: return LEARNER_UI(Learner_GetLanguage(), MudkipKind);
    case NATIONAL_DEX_POOCHYENA: return LEARNER_UI(Learner_GetLanguage(), PoochyenaKind);
    case NATIONAL_DEX_ZIGZAGOON: return LEARNER_UI(Learner_GetLanguage(), ZigzagoonKind);
    case NATIONAL_DEX_WURMPLE: return LEARNER_UI(Learner_GetLanguage(), WurmpleKind);
    case NATIONAL_DEX_LOTAD: return LEARNER_UI(Learner_GetLanguage(), LotadKind);
    case NATIONAL_DEX_SEEDOT: return LEARNER_UI(Learner_GetLanguage(), SeedotKind);
    case NATIONAL_DEX_RALTS: return LEARNER_UI(Learner_GetLanguage(), RaltsKind);
    case NATIONAL_DEX_SURSKIT: return LEARNER_UI(Learner_GetLanguage(), SurskitKind);
    case NATIONAL_DEX_TAILLOW: return LEARNER_UI(Learner_GetLanguage(), TaillowKind);
    case NATIONAL_DEX_WINGULL: return LEARNER_UI(Learner_GetLanguage(), WingullKind);
    case NATIONAL_DEX_SHROOMISH: return LEARNER_UI(Learner_GetLanguage(), ShroomishKind);
    case NATIONAL_DEX_WHISMUR: return LEARNER_UI(Learner_GetLanguage(), WhismurKind);
    case NATIONAL_DEX_SLAKOTH: return LEARNER_UI(Learner_GetLanguage(), SlakothKind);
    case NATIONAL_DEX_NINCADA: return LEARNER_UI(Learner_GetLanguage(), NincadaKind);
    case NATIONAL_DEX_SKITTY: return LEARNER_UI(Learner_GetLanguage(), SkittyKind);
    case NATIONAL_DEX_SABLEYE: return LEARNER_UI(Learner_GetLanguage(), SableyeKind);
    case NATIONAL_DEX_ZANGOOSE: return LEARNER_UI(Learner_GetLanguage(), ZangooseKind);
    case NATIONAL_DEX_SEVIPER: return LEARNER_UI(Learner_GetLanguage(), SeviperKind);
    case NATIONAL_DEX_BARBOACH: return LEARNER_UI(Learner_GetLanguage(), BarboachKind);
    case NATIONAL_DEX_CORPHISH: return LEARNER_UI(Learner_GetLanguage(), CorphishKind);
    case NATIONAL_DEX_BALTOY: return LEARNER_UI(Learner_GetLanguage(), BaltoyKind);
    case NATIONAL_DEX_LILEEP: return LEARNER_UI(Learner_GetLanguage(), LileepKind);
    case NATIONAL_DEX_ANORITH: return LEARNER_UI(Learner_GetLanguage(), AnorithKind);
    case NATIONAL_DEX_FEEBAS: return LEARNER_UI(Learner_GetLanguage(), FeebasKind);
    case NATIONAL_DEX_CASTFORM: return LEARNER_UI(Learner_GetLanguage(), CastformKind);
    case NATIONAL_DEX_KECLEON: return LEARNER_UI(Learner_GetLanguage(), KecleonKind);
    case NATIONAL_DEX_SHUPPET: return LEARNER_UI(Learner_GetLanguage(), ShuppetKind);
    case NATIONAL_DEX_DUSKULL: return LEARNER_UI(Learner_GetLanguage(), DuskullKind);
    case NATIONAL_DEX_TROPIUS: return LEARNER_UI(Learner_GetLanguage(), TropiusKind);
    case NATIONAL_DEX_CHIMECHO: return LEARNER_UI(Learner_GetLanguage(), ChimechoKind);
    case NATIONAL_DEX_ABSOL: return LEARNER_UI(Learner_GetLanguage(), AbsolKind);
    case NATIONAL_DEX_WYNAUT: return LEARNER_UI(Learner_GetLanguage(), WynautKind);
    case NATIONAL_DEX_SNORUNT: return LEARNER_UI(Learner_GetLanguage(), SnoruntKind);
    case NATIONAL_DEX_SPHEAL: return LEARNER_UI(Learner_GetLanguage(), SphealKind);
    case NATIONAL_DEX_CLAMPERL: return LEARNER_UI(Learner_GetLanguage(), ClamperlKind);
    case NATIONAL_DEX_BAGON: return LEARNER_UI(Learner_GetLanguage(), BagonKind);
    case NATIONAL_DEX_MAKUHITA: return LEARNER_UI(Learner_GetLanguage(), MakuhitaKind);
    case NATIONAL_DEX_ARON: return LEARNER_UI(Learner_GetLanguage(), AronKind);
    case NATIONAL_DEX_MEDITITE: return LEARNER_UI(Learner_GetLanguage(), MedititeKind);
    case NATIONAL_DEX_ELECTRIKE: return LEARNER_UI(Learner_GetLanguage(), ElectrikeKind);
    case NATIONAL_DEX_PLUSLE: return LEARNER_UI(Learner_GetLanguage(), PlusleKind);
    case NATIONAL_DEX_MINUN: return LEARNER_UI(Learner_GetLanguage(), MinunKind);
    case NATIONAL_DEX_ROSELIA: return LEARNER_UI(Learner_GetLanguage(), RoseliaKind);
    case NATIONAL_DEX_GULPIN: return LEARNER_UI(Learner_GetLanguage(), GulpinKind);
    case NATIONAL_DEX_NUMEL: return LEARNER_UI(Learner_GetLanguage(), NumelKind);
    case NATIONAL_DEX_SPOINK: return LEARNER_UI(Learner_GetLanguage(), SpoinkKind);
    case NATIONAL_DEX_TRAPINCH: return LEARNER_UI(Learner_GetLanguage(), TrapinchKind);
    case NATIONAL_DEX_SWABLU: return LEARNER_UI(Learner_GetLanguage(), SwabluKind);
    case NATIONAL_DEX_GROVYLE: return LEARNER_UI(Learner_GetLanguage(), GrovyleKind);
    case NATIONAL_DEX_SCEPTILE: return LEARNER_UI(Learner_GetLanguage(), SceptileKind);
    case NATIONAL_DEX_COMBUSKEN: return LEARNER_UI(Learner_GetLanguage(), CombuskenKind);
    case NATIONAL_DEX_BLAZIKEN: return LEARNER_UI(Learner_GetLanguage(), BlazikenKind);
    case NATIONAL_DEX_MARSHTOMP: return LEARNER_UI(Learner_GetLanguage(), MarshtompKind);
    case NATIONAL_DEX_SWAMPERT: return LEARNER_UI(Learner_GetLanguage(), SwampertKind);
    case NATIONAL_DEX_MIGHTYENA: return LEARNER_UI(Learner_GetLanguage(), MightyenaKind);
    case NATIONAL_DEX_LINOONE: return LEARNER_UI(Learner_GetLanguage(), LinooneKind);
    case NATIONAL_DEX_SILCOON: return LEARNER_UI(Learner_GetLanguage(), SilcoonKind);
    case NATIONAL_DEX_BEAUTIFLY: return LEARNER_UI(Learner_GetLanguage(), BeautiflyKind);
    case NATIONAL_DEX_CASCOON: return LEARNER_UI(Learner_GetLanguage(), CascoonKind);
    case NATIONAL_DEX_DUSTOX: return LEARNER_UI(Learner_GetLanguage(), DustoxKind);
    case NATIONAL_DEX_LOMBRE: return LEARNER_UI(Learner_GetLanguage(), LombreKind);
    case NATIONAL_DEX_LUDICOLO: return LEARNER_UI(Learner_GetLanguage(), LudicoloKind);
    case NATIONAL_DEX_NUZLEAF: return LEARNER_UI(Learner_GetLanguage(), NuzleafKind);
    case NATIONAL_DEX_SHIFTRY: return LEARNER_UI(Learner_GetLanguage(), ShiftryKind);
    case NATIONAL_DEX_KIRLIA: return LEARNER_UI(Learner_GetLanguage(), KirliaKind);
    case NATIONAL_DEX_GARDEVOIR: return LEARNER_UI(Learner_GetLanguage(), GardevoirKind);
    case NATIONAL_DEX_MASQUERAIN: return LEARNER_UI(Learner_GetLanguage(), MasquerainKind);
    case NATIONAL_DEX_SWELLOW: return LEARNER_UI(Learner_GetLanguage(), SwellowKind);
    case NATIONAL_DEX_PELIPPER: return LEARNER_UI(Learner_GetLanguage(), PelipperKind);
    case NATIONAL_DEX_BRELOOM: return LEARNER_UI(Learner_GetLanguage(), BreloomKind);
    case NATIONAL_DEX_LOUDRED: return LEARNER_UI(Learner_GetLanguage(), LoudredKind);
    case NATIONAL_DEX_EXPLOUD: return LEARNER_UI(Learner_GetLanguage(), ExploudKind);
    case NATIONAL_DEX_HARIYAMA: return LEARNER_UI(Learner_GetLanguage(), HariyamaKind);
    case NATIONAL_DEX_LAIRON: return LEARNER_UI(Learner_GetLanguage(), LaironKind);
    case NATIONAL_DEX_AGGRON: return LEARNER_UI(Learner_GetLanguage(), AggronKind);
    case NATIONAL_DEX_MEDICHAM: return LEARNER_UI(Learner_GetLanguage(), MedichamKind);
    case NATIONAL_DEX_MANECTRIC: return LEARNER_UI(Learner_GetLanguage(), ManectricKind);
    case NATIONAL_DEX_SWALOT: return LEARNER_UI(Learner_GetLanguage(), SwalotKind);
    case NATIONAL_DEX_CAMERUPT: return LEARNER_UI(Learner_GetLanguage(), CameruptKind);
    case NATIONAL_DEX_GRUMPIG: return LEARNER_UI(Learner_GetLanguage(), GrumpigKind);
    case NATIONAL_DEX_VIBRAVA: return LEARNER_UI(Learner_GetLanguage(), VibravaKind);
    case NATIONAL_DEX_FLYGON: return LEARNER_UI(Learner_GetLanguage(), FlygonKind);
    case NATIONAL_DEX_ALTARIA: return LEARNER_UI(Learner_GetLanguage(), AltariaKind);
    case NATIONAL_DEX_GLALIE: return LEARNER_UI(Learner_GetLanguage(), GlalieKind);
    case NATIONAL_DEX_WALREIN: return LEARNER_UI(Learner_GetLanguage(), WalreinKind);
    case NATIONAL_DEX_HUNTAIL: return LEARNER_UI(Learner_GetLanguage(), HuntailKind);
    case NATIONAL_DEX_GOREBYSS: return LEARNER_UI(Learner_GetLanguage(), GorebyssKind);
    case NATIONAL_DEX_SHELGON: return LEARNER_UI(Learner_GetLanguage(), ShelgonKind);
    case NATIONAL_DEX_SALAMENCE: return LEARNER_UI(Learner_GetLanguage(), SalamenceKind);
    case NATIONAL_DEX_CRADILY: return LEARNER_UI(Learner_GetLanguage(), CradilyKind);
    case NATIONAL_DEX_ARMALDO: return LEARNER_UI(Learner_GetLanguage(), ArmaldoKind);
    case NATIONAL_DEX_BANETTE: return LEARNER_UI(Learner_GetLanguage(), BanetteKind);
    case NATIONAL_DEX_DUSCLOPS: return LEARNER_UI(Learner_GetLanguage(), DusclopsKind);
    case NATIONAL_DEX_METANG: return LEARNER_UI(Learner_GetLanguage(), MetangKind);
    case NATIONAL_DEX_METAGROSS: return LEARNER_UI(Learner_GetLanguage(), MetagrossKind);
    case NATIONAL_DEX_REGIROCK: return LEARNER_UI(Learner_GetLanguage(), RegirockKind);
    case NATIONAL_DEX_REGICE: return LEARNER_UI(Learner_GetLanguage(), RegiceKind);
    case NATIONAL_DEX_REGISTEEL: return LEARNER_UI(Learner_GetLanguage(), RegisteelKind);
    case NATIONAL_DEX_LATIAS: return LEARNER_UI(Learner_GetLanguage(), LatiasKind);
    case NATIONAL_DEX_LATIOS: return LEARNER_UI(Learner_GetLanguage(), LatiosKind);
    case NATIONAL_DEX_KYOGRE: return LEARNER_UI(Learner_GetLanguage(), KyogreKind);
    case NATIONAL_DEX_RAYQUAZA: return LEARNER_UI(Learner_GetLanguage(), RayquazaKind);
    case NATIONAL_DEX_BELDUM: return LEARNER_UI(Learner_GetLanguage(), BeldumKind);
    case NATIONAL_DEX_MAWILE: return LEARNER_UI(Learner_GetLanguage(), MawileKind);
    case NATIONAL_DEX_TORKOAL: return LEARNER_UI(Learner_GetLanguage(), TorkoalKind);
    case NATIONAL_DEX_SPINDA: return LEARNER_UI(Learner_GetLanguage(), SpindaKind);
    case NATIONAL_DEX_CACNEA: return LEARNER_UI(Learner_GetLanguage(), CacneaKind);
    case NATIONAL_DEX_CACTURNE: return LEARNER_UI(Learner_GetLanguage(), CacturneKind);
    case NATIONAL_DEX_LUNATONE: return LEARNER_UI(Learner_GetLanguage(), LunatoneKind);
    case NATIONAL_DEX_SOLROCK: return LEARNER_UI(Learner_GetLanguage(), SolrockKind);
    case NATIONAL_DEX_GROUDON: return LEARNER_UI(Learner_GetLanguage(), GroudonKind);
    case NATIONAL_DEX_JIRACHI: return LEARNER_UI(Learner_GetLanguage(), JirachiKind);
    case NATIONAL_DEX_DEOXYS: return LEARNER_UI(Learner_GetLanguage(), DeoxysKind);
    case NATIONAL_DEX_VIGOROTH: return LEARNER_UI(Learner_GetLanguage(), VigorothKind);
    case NATIONAL_DEX_SLAKING: return LEARNER_UI(Learner_GetLanguage(), SlakingKind);
    case NATIONAL_DEX_ABRA: return LEARNER_UI(Learner_GetLanguage(), AbraKind);
    case NATIONAL_DEX_KADABRA: return LEARNER_UI(Learner_GetLanguage(), KadabraKind);
    case NATIONAL_DEX_ALAKAZAM: return LEARNER_UI(Learner_GetLanguage(), AlakazamKind);
    case NATIONAL_DEX_NINJASK: return LEARNER_UI(Learner_GetLanguage(), NinjaskKind);
    case NATIONAL_DEX_SHEDINJA: return LEARNER_UI(Learner_GetLanguage(), ShedinjaKind);
    case NATIONAL_DEX_GOLDEEN: return LEARNER_UI(Learner_GetLanguage(), GoldeenKind);
    case NATIONAL_DEX_SEAKING: return LEARNER_UI(Learner_GetLanguage(), SeakingKind);
    case NATIONAL_DEX_MAGIKARP: return LEARNER_UI(Learner_GetLanguage(), MagikarpKind);
    case NATIONAL_DEX_GYARADOS: return LEARNER_UI(Learner_GetLanguage(), GyaradosKind);
    case NATIONAL_DEX_AZURILL: return LEARNER_UI(Learner_GetLanguage(), AzurillKind);
    case NATIONAL_DEX_MARILL: return LEARNER_UI(Learner_GetLanguage(), MarillKind);
    case NATIONAL_DEX_AZUMARILL: return LEARNER_UI(Learner_GetLanguage(), AzumarillKind);
    case NATIONAL_DEX_GEODUDE: return LEARNER_UI(Learner_GetLanguage(), GeodudeKind);
    case NATIONAL_DEX_GRAVELER: return LEARNER_UI(Learner_GetLanguage(), GravelerKind);
    case NATIONAL_DEX_GOLEM: return LEARNER_UI(Learner_GetLanguage(), GolemKind);
    case NATIONAL_DEX_NOSEPASS: return LEARNER_UI(Learner_GetLanguage(), NosepassKind);
    case NATIONAL_DEX_DELCATTY: return LEARNER_UI(Learner_GetLanguage(), DelcattyKind);
    case NATIONAL_DEX_ZUBAT: return LEARNER_UI(Learner_GetLanguage(), ZubatKind);
    case NATIONAL_DEX_GOLBAT: return LEARNER_UI(Learner_GetLanguage(), GolbatKind);
    case NATIONAL_DEX_CROBAT: return LEARNER_UI(Learner_GetLanguage(), CrobatKind);
    case NATIONAL_DEX_TENTACOOL: return LEARNER_UI(Learner_GetLanguage(), TentacoolKind);
    case NATIONAL_DEX_TENTACRUEL: return LEARNER_UI(Learner_GetLanguage(), TentacruelKind);
    case NATIONAL_DEX_MACHOP: return LEARNER_UI(Learner_GetLanguage(), MachopKind);
    case NATIONAL_DEX_MACHOKE: return LEARNER_UI(Learner_GetLanguage(), MachokeKind);
    case NATIONAL_DEX_MACHAMP: return LEARNER_UI(Learner_GetLanguage(), MachampKind);
    case NATIONAL_DEX_MAGNEMITE: return LEARNER_UI(Learner_GetLanguage(), MagnemiteKind);
    case NATIONAL_DEX_MAGNETON: return LEARNER_UI(Learner_GetLanguage(), MagnetonKind);
    case NATIONAL_DEX_VOLTORB: return LEARNER_UI(Learner_GetLanguage(), VoltorbKind);
    case NATIONAL_DEX_ELECTRODE: return LEARNER_UI(Learner_GetLanguage(), ElectrodeKind);
    case NATIONAL_DEX_VOLBEAT: return LEARNER_UI(Learner_GetLanguage(), VolbeatKind);
    case NATIONAL_DEX_ILLUMISE: return LEARNER_UI(Learner_GetLanguage(), IllumiseKind);
    case NATIONAL_DEX_ODDISH: return LEARNER_UI(Learner_GetLanguage(), OddishKind);
    case NATIONAL_DEX_GLOOM: return LEARNER_UI(Learner_GetLanguage(), GloomKind);
    case NATIONAL_DEX_VILEPLUME: return LEARNER_UI(Learner_GetLanguage(), VileplumeKind);
    case NATIONAL_DEX_BELLOSSOM: return LEARNER_UI(Learner_GetLanguage(), BellossomKind);
    case NATIONAL_DEX_DODUO: return LEARNER_UI(Learner_GetLanguage(), DoduoKind);
    case NATIONAL_DEX_DODRIO: return LEARNER_UI(Learner_GetLanguage(), DodrioKind);
    case NATIONAL_DEX_CARVANHA: return LEARNER_UI(Learner_GetLanguage(), CarvanhaKind);
    case NATIONAL_DEX_SHARPEDO: return LEARNER_UI(Learner_GetLanguage(), SharpedoKind);
    case NATIONAL_DEX_WAILMER: return LEARNER_UI(Learner_GetLanguage(), WailmerKind);
    case NATIONAL_DEX_WAILORD: return LEARNER_UI(Learner_GetLanguage(), WailordKind);
    case NATIONAL_DEX_SLUGMA: return LEARNER_UI(Learner_GetLanguage(), SlugmaKind);
    case NATIONAL_DEX_MAGCARGO: return LEARNER_UI(Learner_GetLanguage(), MagcargoKind);
    case NATIONAL_DEX_GRIMER: return LEARNER_UI(Learner_GetLanguage(), GrimerKind);
    case NATIONAL_DEX_MUK: return LEARNER_UI(Learner_GetLanguage(), MukKind);
    case NATIONAL_DEX_KOFFING: return LEARNER_UI(Learner_GetLanguage(), KoffingKind);
    case NATIONAL_DEX_WEEZING: return LEARNER_UI(Learner_GetLanguage(), WeezingKind);
    case NATIONAL_DEX_SANDSHREW: return LEARNER_UI(Learner_GetLanguage(), SandshrewKind);
    case NATIONAL_DEX_SANDSLASH: return LEARNER_UI(Learner_GetLanguage(), SandslashKind);
    case NATIONAL_DEX_SKARMORY: return LEARNER_UI(Learner_GetLanguage(), SkarmoryKind);
    case NATIONAL_DEX_WHISCASH: return LEARNER_UI(Learner_GetLanguage(), WhiscashKind);
    case NATIONAL_DEX_CRAWDAUNT: return LEARNER_UI(Learner_GetLanguage(), CrawdauntKind);
    case NATIONAL_DEX_CLAYDOL: return LEARNER_UI(Learner_GetLanguage(), ClaydolKind);
    case NATIONAL_DEX_IGGLYBUFF: return LEARNER_UI(Learner_GetLanguage(), IgglybuffKind);
    case NATIONAL_DEX_JIGGLYPUFF: return LEARNER_UI(Learner_GetLanguage(), JigglypuffKind);
    case NATIONAL_DEX_WIGGLYTUFF: return LEARNER_UI(Learner_GetLanguage(), WigglytuffKind);
    case NATIONAL_DEX_MILOTIC: return LEARNER_UI(Learner_GetLanguage(), MiloticKind);
    case NATIONAL_DEX_STARYU: return LEARNER_UI(Learner_GetLanguage(), StaryuKind);
    case NATIONAL_DEX_STARMIE: return LEARNER_UI(Learner_GetLanguage(), StarmieKind);
    case NATIONAL_DEX_VULPIX: return LEARNER_UI(Learner_GetLanguage(), VulpixKind);
    case NATIONAL_DEX_NINETALES: return LEARNER_UI(Learner_GetLanguage(), NinetalesKind);
    case NATIONAL_DEX_PICHU: return LEARNER_UI(Learner_GetLanguage(), PichuKind);
    case NATIONAL_DEX_PIKACHU: return LEARNER_UI(Learner_GetLanguage(), PikachuKind);
    case NATIONAL_DEX_RAICHU: return LEARNER_UI(Learner_GetLanguage(), RaichuKind);
    case NATIONAL_DEX_PSYDUCK: return LEARNER_UI(Learner_GetLanguage(), PsyduckKind);
    case NATIONAL_DEX_GOLDUCK: return LEARNER_UI(Learner_GetLanguage(), GolduckKind);
    case NATIONAL_DEX_WOBBUFFET: return LEARNER_UI(Learner_GetLanguage(), WobbuffetKind);
    case NATIONAL_DEX_NATU: return LEARNER_UI(Learner_GetLanguage(), NatuKind);
    case NATIONAL_DEX_XATU: return LEARNER_UI(Learner_GetLanguage(), XatuKind);
    case NATIONAL_DEX_GIRAFARIG: return LEARNER_UI(Learner_GetLanguage(), GirafarigKind);
    case NATIONAL_DEX_PHANPY: return LEARNER_UI(Learner_GetLanguage(), PhanpyKind);
    case NATIONAL_DEX_DONPHAN: return LEARNER_UI(Learner_GetLanguage(), DonphanKind);
    case NATIONAL_DEX_PINSIR: return LEARNER_UI(Learner_GetLanguage(), PinsirKind);
    case NATIONAL_DEX_HERACROSS: return LEARNER_UI(Learner_GetLanguage(), HeracrossKind);
    case NATIONAL_DEX_RHYHORN: return LEARNER_UI(Learner_GetLanguage(), RhyhornKind);
    case NATIONAL_DEX_RHYDON: return LEARNER_UI(Learner_GetLanguage(), RhydonKind);
    case NATIONAL_DEX_SEALEO: return LEARNER_UI(Learner_GetLanguage(), SealeoKind);
    case NATIONAL_DEX_RELICANTH: return LEARNER_UI(Learner_GetLanguage(), RelicanthKind);
    case NATIONAL_DEX_CORSOLA: return LEARNER_UI(Learner_GetLanguage(), CorsolaKind);
    case NATIONAL_DEX_CHINCHOU: return LEARNER_UI(Learner_GetLanguage(), ChinchouKind);
    case NATIONAL_DEX_LANTURN: return LEARNER_UI(Learner_GetLanguage(), LanturnKind);
    case NATIONAL_DEX_LUVDISC: return LEARNER_UI(Learner_GetLanguage(), LuvdiscKind);
    case NATIONAL_DEX_HORSEA: return LEARNER_UI(Learner_GetLanguage(), HorseaKind);
    case NATIONAL_DEX_SEADRA: return LEARNER_UI(Learner_GetLanguage(), SeadraKind);
    case NATIONAL_DEX_KINGDRA: return LEARNER_UI(Learner_GetLanguage(), KingdraKind);
    default: return fallback;
    }
}

static const u8 *LearnerDexDescription(u16 dexNum, u8 page, const u8 *fallback)
{
    switch (dexNum)
    {
    case NATIONAL_DEX_URSARING: return page ? LEARNER_UI(Learner_GetLanguage(), UrsaringDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), UrsaringDexPageOne);
    case NATIONAL_DEX_SWINUB: return page ? LEARNER_UI(Learner_GetLanguage(), SwinubDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SwinubDexPageOne);
    case NATIONAL_DEX_PILOSWINE: return page ? LEARNER_UI(Learner_GetLanguage(), PiloswineDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PiloswineDexPageOne);
    case NATIONAL_DEX_REMORAID: return page ? LEARNER_UI(Learner_GetLanguage(), RemoraidDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RemoraidDexPageOne);
    case NATIONAL_DEX_OCTILLERY: return page ? LEARNER_UI(Learner_GetLanguage(), OctilleryDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), OctilleryDexPageOne);
    case NATIONAL_DEX_DELIBIRD: return page ? LEARNER_UI(Learner_GetLanguage(), DelibirdDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DelibirdDexPageOne);
    case NATIONAL_DEX_MANTINE: return page ? LEARNER_UI(Learner_GetLanguage(), MantineDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MantineDexPageOne);
    case NATIONAL_DEX_HOUNDOUR: return page ? LEARNER_UI(Learner_GetLanguage(), HoundourDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HoundourDexPageOne);
    case NATIONAL_DEX_HOUNDOOM: return page ? LEARNER_UI(Learner_GetLanguage(), HoundoomDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HoundoomDexPageOne);
    case NATIONAL_DEX_PORYGON2: return page ? LEARNER_UI(Learner_GetLanguage(), PorygonTwoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PorygonTwoDexPageOne);
    case NATIONAL_DEX_STANTLER: return page ? LEARNER_UI(Learner_GetLanguage(), StantlerDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), StantlerDexPageOne);
    case NATIONAL_DEX_SMEARGLE: return page ? LEARNER_UI(Learner_GetLanguage(), SmeargleDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SmeargleDexPageOne);
    case NATIONAL_DEX_TYROGUE: return page ? LEARNER_UI(Learner_GetLanguage(), TyrogueDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TyrogueDexPageOne);
    case NATIONAL_DEX_HITMONTOP: return page ? LEARNER_UI(Learner_GetLanguage(), HitmontopDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HitmontopDexPageOne);
    case NATIONAL_DEX_SMOOCHUM: return page ? LEARNER_UI(Learner_GetLanguage(), SmoochumDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SmoochumDexPageOne);
    case NATIONAL_DEX_ELEKID: return page ? LEARNER_UI(Learner_GetLanguage(), ElekidDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ElekidDexPageOne);
    case NATIONAL_DEX_MAGBY: return page ? LEARNER_UI(Learner_GetLanguage(), MagbyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MagbyDexPageOne);
    case NATIONAL_DEX_MILTANK: return page ? LEARNER_UI(Learner_GetLanguage(), MiltankDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MiltankDexPageOne);
    case NATIONAL_DEX_BLISSEY: return page ? LEARNER_UI(Learner_GetLanguage(), BlisseyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BlisseyDexPageOne);
    case NATIONAL_DEX_RAIKOU: return page ? LEARNER_UI(Learner_GetLanguage(), RaikouDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RaikouDexPageOne);
    case NATIONAL_DEX_ENTEI: return page ? LEARNER_UI(Learner_GetLanguage(), EnteiDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), EnteiDexPageOne);
    case NATIONAL_DEX_SUICUNE: return page ? LEARNER_UI(Learner_GetLanguage(), SuicuneDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SuicuneDexPageOne);
    case NATIONAL_DEX_LARVITAR: return page ? LEARNER_UI(Learner_GetLanguage(), LarvitarDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LarvitarDexPageOne);
    case NATIONAL_DEX_PUPITAR: return page ? LEARNER_UI(Learner_GetLanguage(), PupitarDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PupitarDexPageOne);
    case NATIONAL_DEX_TYRANITAR: return page ? LEARNER_UI(Learner_GetLanguage(), TyranitarDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TyranitarDexPageOne);
    case NATIONAL_DEX_LUGIA: return page ? LEARNER_UI(Learner_GetLanguage(), LugiaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LugiaDexPageOne);
    case NATIONAL_DEX_HO_OH: return page ? LEARNER_UI(Learner_GetLanguage(), HoOhDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HoOhDexPageOne);
    case NATIONAL_DEX_CELEBI: return page ? LEARNER_UI(Learner_GetLanguage(), CelebiDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CelebiDexPageOne);
    case NATIONAL_DEX_POLITOED: return page ? LEARNER_UI(Learner_GetLanguage(), PolitoedDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PolitoedDexPageOne);
    case NATIONAL_DEX_HOPPIP: return page ? LEARNER_UI(Learner_GetLanguage(), HoppipDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HoppipDexPageOne);
    case NATIONAL_DEX_SKIPLOOM: return page ? LEARNER_UI(Learner_GetLanguage(), SkiploomDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SkiploomDexPageOne);
    case NATIONAL_DEX_JUMPLUFF: return page ? LEARNER_UI(Learner_GetLanguage(), JumpluffDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), JumpluffDexPageOne);
    case NATIONAL_DEX_AIPOM: return page ? LEARNER_UI(Learner_GetLanguage(), AipomDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), AipomDexPageOne);
    case NATIONAL_DEX_SUNKERN: return page ? LEARNER_UI(Learner_GetLanguage(), SunkernDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SunkernDexPageOne);
    case NATIONAL_DEX_SUNFLORA: return page ? LEARNER_UI(Learner_GetLanguage(), SunfloraDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SunfloraDexPageOne);
    case NATIONAL_DEX_YANMA: return page ? LEARNER_UI(Learner_GetLanguage(), YanmaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), YanmaDexPageOne);
    case NATIONAL_DEX_WOOPER: return page ? LEARNER_UI(Learner_GetLanguage(), WooperDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WooperDexPageOne);
    case NATIONAL_DEX_QUAGSIRE: return page ? LEARNER_UI(Learner_GetLanguage(), QuagsireDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), QuagsireDexPageOne);
    case NATIONAL_DEX_ESPEON: return page ? LEARNER_UI(Learner_GetLanguage(), EspeonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), EspeonDexPageOne);
    case NATIONAL_DEX_UMBREON: return page ? LEARNER_UI(Learner_GetLanguage(), UmbreonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), UmbreonDexPageOne);
    case NATIONAL_DEX_MURKROW: return page ? LEARNER_UI(Learner_GetLanguage(), MurkrowDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MurkrowDexPageOne);
    case NATIONAL_DEX_SLOWKING: return page ? LEARNER_UI(Learner_GetLanguage(), SlowkingDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SlowkingDexPageOne);
    case NATIONAL_DEX_MISDREAVUS: return page ? LEARNER_UI(Learner_GetLanguage(), MisdreavusDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MisdreavusDexPageOne);
    case NATIONAL_DEX_UNOWN: return page ? LEARNER_UI(Learner_GetLanguage(), UnownDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), UnownDexPageOne);
    case NATIONAL_DEX_PINECO: return page ? LEARNER_UI(Learner_GetLanguage(), PinecoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PinecoDexPageOne);
    case NATIONAL_DEX_FORRETRESS: return page ? LEARNER_UI(Learner_GetLanguage(), ForretressDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ForretressDexPageOne);
    case NATIONAL_DEX_DUNSPARCE: return page ? LEARNER_UI(Learner_GetLanguage(), DunsparceDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DunsparceDexPageOne);
    case NATIONAL_DEX_GLIGAR: return page ? LEARNER_UI(Learner_GetLanguage(), GligarDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GligarDexPageOne);
    case NATIONAL_DEX_STEELIX: return page ? LEARNER_UI(Learner_GetLanguage(), SteelixDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SteelixDexPageOne);
    case NATIONAL_DEX_SNUBBULL: return page ? LEARNER_UI(Learner_GetLanguage(), SnubbullDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SnubbullDexPageOne);
    case NATIONAL_DEX_GRANBULL: return page ? LEARNER_UI(Learner_GetLanguage(), GranbullDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GranbullDexPageOne);
    case NATIONAL_DEX_QWILFISH: return page ? LEARNER_UI(Learner_GetLanguage(), QwilfishDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), QwilfishDexPageOne);
    case NATIONAL_DEX_SCIZOR: return page ? LEARNER_UI(Learner_GetLanguage(), ScizorDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ScizorDexPageOne);
    case NATIONAL_DEX_SHUCKLE: return page ? LEARNER_UI(Learner_GetLanguage(), ShuckleDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ShuckleDexPageOne);
    case NATIONAL_DEX_SNEASEL: return page ? LEARNER_UI(Learner_GetLanguage(), SneaselDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SneaselDexPageOne);
    case NATIONAL_DEX_TEDDIURSA: return page ? LEARNER_UI(Learner_GetLanguage(), TeddiursaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TeddiursaDexPageOne);
    case NATIONAL_DEX_CHIKORITA: return page ? LEARNER_UI(Learner_GetLanguage(), ChikoritaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ChikoritaDexPageOne);
    case NATIONAL_DEX_BAYLEEF: return page ? LEARNER_UI(Learner_GetLanguage(), BayleefDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BayleefDexPageOne);
    case NATIONAL_DEX_MEGANIUM: return page ? LEARNER_UI(Learner_GetLanguage(), MeganiumDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MeganiumDexPageOne);
    case NATIONAL_DEX_CYNDAQUIL: return page ? LEARNER_UI(Learner_GetLanguage(), CyndaquilDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CyndaquilDexPageOne);
    case NATIONAL_DEX_QUILAVA: return page ? LEARNER_UI(Learner_GetLanguage(), QuilavaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), QuilavaDexPageOne);
    case NATIONAL_DEX_TYPHLOSION: return page ? LEARNER_UI(Learner_GetLanguage(), TyphlosionDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TyphlosionDexPageOne);
    case NATIONAL_DEX_TOTODILE: return page ? LEARNER_UI(Learner_GetLanguage(), TotodileDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TotodileDexPageOne);
    case NATIONAL_DEX_CROCONAW: return page ? LEARNER_UI(Learner_GetLanguage(), CroconawDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CroconawDexPageOne);
    case NATIONAL_DEX_FERALIGATR: return page ? LEARNER_UI(Learner_GetLanguage(), FeraligatrDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), FeraligatrDexPageOne);
    case NATIONAL_DEX_SENTRET: return page ? LEARNER_UI(Learner_GetLanguage(), SentretDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SentretDexPageOne);
    case NATIONAL_DEX_FURRET: return page ? LEARNER_UI(Learner_GetLanguage(), FurretDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), FurretDexPageOne);
    case NATIONAL_DEX_HOOTHOOT: return page ? LEARNER_UI(Learner_GetLanguage(), HoothootDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HoothootDexPageOne);
    case NATIONAL_DEX_NOCTOWL: return page ? LEARNER_UI(Learner_GetLanguage(), NoctowlDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NoctowlDexPageOne);
    case NATIONAL_DEX_LEDYBA: return page ? LEARNER_UI(Learner_GetLanguage(), LedybaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LedybaDexPageOne);
    case NATIONAL_DEX_LEDIAN: return page ? LEARNER_UI(Learner_GetLanguage(), LedianDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LedianDexPageOne);
    case NATIONAL_DEX_SPINARAK: return page ? LEARNER_UI(Learner_GetLanguage(), SpinarakDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SpinarakDexPageOne);
    case NATIONAL_DEX_ARIADOS: return page ? LEARNER_UI(Learner_GetLanguage(), AriadosDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), AriadosDexPageOne);
    case NATIONAL_DEX_CLEFFA: return page ? LEARNER_UI(Learner_GetLanguage(), CleffaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CleffaDexPageOne);
    case NATIONAL_DEX_TOGEPI: return page ? LEARNER_UI(Learner_GetLanguage(), TogepiDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TogepiDexPageOne);
    case NATIONAL_DEX_TOGETIC: return page ? LEARNER_UI(Learner_GetLanguage(), TogeticDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TogeticDexPageOne);
    case NATIONAL_DEX_MAREEP: return page ? LEARNER_UI(Learner_GetLanguage(), MareepDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MareepDexPageOne);
    case NATIONAL_DEX_FLAAFFY: return page ? LEARNER_UI(Learner_GetLanguage(), FlaaffyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), FlaaffyDexPageOne);
    case NATIONAL_DEX_AMPHAROS: return page ? LEARNER_UI(Learner_GetLanguage(), AmpharosDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), AmpharosDexPageOne);
    case NATIONAL_DEX_SUDOWOODO: return page ? LEARNER_UI(Learner_GetLanguage(), SudowoodoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SudowoodoDexPageOne);
    case NATIONAL_DEX_EXEGGCUTE: return page ? LEARNER_UI(Learner_GetLanguage(), ExeggcuteDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ExeggcuteDexPageOne);
    case NATIONAL_DEX_EXEGGUTOR: return page ? LEARNER_UI(Learner_GetLanguage(), ExeggutorDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ExeggutorDexPageOne);
    case NATIONAL_DEX_CUBONE: return page ? LEARNER_UI(Learner_GetLanguage(), CuboneDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CuboneDexPageOne);
    case NATIONAL_DEX_MAROWAK: return page ? LEARNER_UI(Learner_GetLanguage(), MarowakDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MarowakDexPageOne);
    case NATIONAL_DEX_HITMONLEE: return page ? LEARNER_UI(Learner_GetLanguage(), HitmonleeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HitmonleeDexPageOne);
    case NATIONAL_DEX_HITMONCHAN: return page ? LEARNER_UI(Learner_GetLanguage(), HitmonchanDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HitmonchanDexPageOne);
    case NATIONAL_DEX_LICKITUNG: return page ? LEARNER_UI(Learner_GetLanguage(), LickitungDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LickitungDexPageOne);
    case NATIONAL_DEX_CHANSEY: return page ? LEARNER_UI(Learner_GetLanguage(), ChanseyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ChanseyDexPageOne);
    case NATIONAL_DEX_TANGELA: return page ? LEARNER_UI(Learner_GetLanguage(), TangelaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TangelaDexPageOne);
    case NATIONAL_DEX_KANGASKHAN: return page ? LEARNER_UI(Learner_GetLanguage(), KangaskhanDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), KangaskhanDexPageOne);
    case NATIONAL_DEX_MR_MIME: return page ? LEARNER_UI(Learner_GetLanguage(), MrMimeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MrMimeDexPageOne);
    case NATIONAL_DEX_SCYTHER: return page ? LEARNER_UI(Learner_GetLanguage(), ScytherDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ScytherDexPageOne);
    case NATIONAL_DEX_JYNX: return page ? LEARNER_UI(Learner_GetLanguage(), JynxDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), JynxDexPageOne);
    case NATIONAL_DEX_ELECTABUZZ: return page ? LEARNER_UI(Learner_GetLanguage(), ElectabuzzDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ElectabuzzDexPageOne);
    case NATIONAL_DEX_MAGMAR: return page ? LEARNER_UI(Learner_GetLanguage(), MagmarDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MagmarDexPageOne);
    case NATIONAL_DEX_TAUROS: return page ? LEARNER_UI(Learner_GetLanguage(), TaurosDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TaurosDexPageOne);
    case NATIONAL_DEX_LAPRAS: return page ? LEARNER_UI(Learner_GetLanguage(), LaprasDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LaprasDexPageOne);
    case NATIONAL_DEX_DITTO: return page ? LEARNER_UI(Learner_GetLanguage(), DittoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DittoDexPageOne);
    case NATIONAL_DEX_EEVEE: return page ? LEARNER_UI(Learner_GetLanguage(), EeveeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), EeveeDexPageOne);
    case NATIONAL_DEX_VAPOREON: return page ? LEARNER_UI(Learner_GetLanguage(), VaporeonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), VaporeonDexPageOne);
    case NATIONAL_DEX_JOLTEON: return page ? LEARNER_UI(Learner_GetLanguage(), JolteonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), JolteonDexPageOne);
    case NATIONAL_DEX_FLAREON: return page ? LEARNER_UI(Learner_GetLanguage(), FlareonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), FlareonDexPageOne);
    case NATIONAL_DEX_PORYGON: return page ? LEARNER_UI(Learner_GetLanguage(), PorygonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PorygonDexPageOne);
    case NATIONAL_DEX_OMANYTE: return page ? LEARNER_UI(Learner_GetLanguage(), OmanyteDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), OmanyteDexPageOne);
    case NATIONAL_DEX_OMASTAR: return page ? LEARNER_UI(Learner_GetLanguage(), OmastarDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), OmastarDexPageOne);
    case NATIONAL_DEX_KABUTO: return page ? LEARNER_UI(Learner_GetLanguage(), KabutoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), KabutoDexPageOne);
    case NATIONAL_DEX_KABUTOPS: return page ? LEARNER_UI(Learner_GetLanguage(), KabutopsDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), KabutopsDexPageOne);
    case NATIONAL_DEX_AERODACTYL: return page ? LEARNER_UI(Learner_GetLanguage(), AerodactylDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), AerodactylDexPageOne);
    case NATIONAL_DEX_SNORLAX: return page ? LEARNER_UI(Learner_GetLanguage(), SnorlaxDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SnorlaxDexPageOne);
    case NATIONAL_DEX_ARTICUNO: return page ? LEARNER_UI(Learner_GetLanguage(), ArticunoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ArticunoDexPageOne);
    case NATIONAL_DEX_ZAPDOS: return page ? LEARNER_UI(Learner_GetLanguage(), ZapdosDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ZapdosDexPageOne);
    case NATIONAL_DEX_MOLTRES: return page ? LEARNER_UI(Learner_GetLanguage(), MoltresDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MoltresDexPageOne);
    case NATIONAL_DEX_DRATINI: return page ? LEARNER_UI(Learner_GetLanguage(), DratiniDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DratiniDexPageOne);
    case NATIONAL_DEX_DRAGONAIR: return page ? LEARNER_UI(Learner_GetLanguage(), DragonairDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DragonairDexPageOne);
    case NATIONAL_DEX_DRAGONITE: return page ? LEARNER_UI(Learner_GetLanguage(), DragoniteDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DragoniteDexPageOne);
    case NATIONAL_DEX_MEWTWO: return page ? LEARNER_UI(Learner_GetLanguage(), MewtwoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MewtwoDexPageOne);
    case NATIONAL_DEX_MEW: return page ? LEARNER_UI(Learner_GetLanguage(), MewDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MewDexPageOne);
    case NATIONAL_DEX_NIDORAN_F: return page ? LEARNER_UI(Learner_GetLanguage(), NidoranFDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NidoranFDexPageOne);
    case NATIONAL_DEX_NIDORINA: return page ? LEARNER_UI(Learner_GetLanguage(), NidorinaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NidorinaDexPageOne);
    case NATIONAL_DEX_NIDOQUEEN: return page ? LEARNER_UI(Learner_GetLanguage(), NidoqueenDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NidoqueenDexPageOne);
    case NATIONAL_DEX_NIDORAN_M: return page ? LEARNER_UI(Learner_GetLanguage(), NidoranMDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NidoranMDexPageOne);
    case NATIONAL_DEX_NIDORINO: return page ? LEARNER_UI(Learner_GetLanguage(), NidorinoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NidorinoDexPageOne);
    case NATIONAL_DEX_NIDOKING: return page ? LEARNER_UI(Learner_GetLanguage(), NidokingDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NidokingDexPageOne);
    case NATIONAL_DEX_PONYTA: return page ? LEARNER_UI(Learner_GetLanguage(), PonytaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PonytaDexPageOne);
    case NATIONAL_DEX_RAPIDASH: return page ? LEARNER_UI(Learner_GetLanguage(), RapidashDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RapidashDexPageOne);
    case NATIONAL_DEX_SLOWPOKE: return page ? LEARNER_UI(Learner_GetLanguage(), SlowpokeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SlowpokeDexPageOne);
    case NATIONAL_DEX_SLOWBRO: return page ? LEARNER_UI(Learner_GetLanguage(), SlowbroDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SlowbroDexPageOne);
    case NATIONAL_DEX_FARFETCHD: return page ? LEARNER_UI(Learner_GetLanguage(), FarfetchdDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), FarfetchdDexPageOne);
    case NATIONAL_DEX_SEEL: return page ? LEARNER_UI(Learner_GetLanguage(), SeelDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SeelDexPageOne);
    case NATIONAL_DEX_DEWGONG: return page ? LEARNER_UI(Learner_GetLanguage(), DewgongDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DewgongDexPageOne);
    case NATIONAL_DEX_SHELLDER: return page ? LEARNER_UI(Learner_GetLanguage(), ShellderDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ShellderDexPageOne);
    case NATIONAL_DEX_CLOYSTER: return page ? LEARNER_UI(Learner_GetLanguage(), CloysterDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CloysterDexPageOne);
    case NATIONAL_DEX_GASTLY: return page ? LEARNER_UI(Learner_GetLanguage(), GastlyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GastlyDexPageOne);
    case NATIONAL_DEX_HAUNTER: return page ? LEARNER_UI(Learner_GetLanguage(), HaunterDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HaunterDexPageOne);
    case NATIONAL_DEX_GENGAR: return page ? LEARNER_UI(Learner_GetLanguage(), GengarDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GengarDexPageOne);
    case NATIONAL_DEX_ONIX: return page ? LEARNER_UI(Learner_GetLanguage(), OnixDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), OnixDexPageOne);
    case NATIONAL_DEX_DROWZEE: return page ? LEARNER_UI(Learner_GetLanguage(), DrowzeeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DrowzeeDexPageOne);
    case NATIONAL_DEX_HYPNO: return page ? LEARNER_UI(Learner_GetLanguage(), HypnoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HypnoDexPageOne);
    case NATIONAL_DEX_KRABBY: return page ? LEARNER_UI(Learner_GetLanguage(), KrabbyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), KrabbyDexPageOne);
    case NATIONAL_DEX_KINGLER: return page ? LEARNER_UI(Learner_GetLanguage(), KinglerDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), KinglerDexPageOne);
    case NATIONAL_DEX_CLEFAIRY: return page ? LEARNER_UI(Learner_GetLanguage(), ClefairyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ClefairyDexPageOne);
    case NATIONAL_DEX_CLEFABLE: return page ? LEARNER_UI(Learner_GetLanguage(), ClefableDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ClefableDexPageOne);
    case NATIONAL_DEX_PARAS: return page ? LEARNER_UI(Learner_GetLanguage(), ParasDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ParasDexPageOne);
    case NATIONAL_DEX_PARASECT: return page ? LEARNER_UI(Learner_GetLanguage(), ParasectDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ParasectDexPageOne);
    case NATIONAL_DEX_VENONAT: return page ? LEARNER_UI(Learner_GetLanguage(), VenonatDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), VenonatDexPageOne);
    case NATIONAL_DEX_VENOMOTH: return page ? LEARNER_UI(Learner_GetLanguage(), VenomothDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), VenomothDexPageOne);
    case NATIONAL_DEX_DIGLETT: return page ? LEARNER_UI(Learner_GetLanguage(), DiglettDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DiglettDexPageOne);
    case NATIONAL_DEX_DUGTRIO: return page ? LEARNER_UI(Learner_GetLanguage(), DugtrioDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DugtrioDexPageOne);
    case NATIONAL_DEX_MEOWTH: return page ? LEARNER_UI(Learner_GetLanguage(), MeowthDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MeowthDexPageOne);
    case NATIONAL_DEX_PERSIAN: return page ? LEARNER_UI(Learner_GetLanguage(), PersianDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PersianDexPageOne);
    case NATIONAL_DEX_MANKEY: return page ? LEARNER_UI(Learner_GetLanguage(), MankeyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MankeyDexPageOne);
    case NATIONAL_DEX_PRIMEAPE: return page ? LEARNER_UI(Learner_GetLanguage(), PrimeapeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PrimeapeDexPageOne);
    case NATIONAL_DEX_GROWLITHE: return page ? LEARNER_UI(Learner_GetLanguage(), GrowlitheDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GrowlitheDexPageOne);
    case NATIONAL_DEX_ARCANINE: return page ? LEARNER_UI(Learner_GetLanguage(), ArcanineDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ArcanineDexPageOne);
    case NATIONAL_DEX_POLIWAG: return page ? LEARNER_UI(Learner_GetLanguage(), PoliwagDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PoliwagDexPageOne);
    case NATIONAL_DEX_POLIWHIRL: return page ? LEARNER_UI(Learner_GetLanguage(), PoliwhirlDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PoliwhirlDexPageOne);
    case NATIONAL_DEX_POLIWRATH: return page ? LEARNER_UI(Learner_GetLanguage(), PoliwrathDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PoliwrathDexPageOne);
    case NATIONAL_DEX_BELLSPROUT: return page ? LEARNER_UI(Learner_GetLanguage(), BellsproutDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BellsproutDexPageOne);
    case NATIONAL_DEX_WEEPINBELL: return page ? LEARNER_UI(Learner_GetLanguage(), WeepinbellDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WeepinbellDexPageOne);
    case NATIONAL_DEX_VICTREEBEL: return page ? LEARNER_UI(Learner_GetLanguage(), VictreebelDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), VictreebelDexPageOne);
    case NATIONAL_DEX_CATERPIE: return page ? LEARNER_UI(Learner_GetLanguage(), CaterpieDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CaterpieDexPageOne);
    case NATIONAL_DEX_METAPOD: return page ? LEARNER_UI(Learner_GetLanguage(), MetapodDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MetapodDexPageOne);
    case NATIONAL_DEX_BUTTERFREE: return page ? LEARNER_UI(Learner_GetLanguage(), ButterfreeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ButterfreeDexPageOne);
    case NATIONAL_DEX_WEEDLE: return page ? LEARNER_UI(Learner_GetLanguage(), WeedleDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WeedleDexPageOne);
    case NATIONAL_DEX_KAKUNA: return page ? LEARNER_UI(Learner_GetLanguage(), KakunaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), KakunaDexPageOne);
    case NATIONAL_DEX_BEEDRILL: return page ? LEARNER_UI(Learner_GetLanguage(), BeedrillDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BeedrillDexPageOne);
    case NATIONAL_DEX_PIDGEY: return page ? LEARNER_UI(Learner_GetLanguage(), PidgeyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PidgeyDexPageOne);
    case NATIONAL_DEX_PIDGEOTTO: return page ? LEARNER_UI(Learner_GetLanguage(), PidgeottoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PidgeottoDexPageOne);
    case NATIONAL_DEX_PIDGEOT: return page ? LEARNER_UI(Learner_GetLanguage(), PidgeotDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PidgeotDexPageOne);
    case NATIONAL_DEX_RATTATA: return page ? LEARNER_UI(Learner_GetLanguage(), RattataDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RattataDexPageOne);
    case NATIONAL_DEX_RATICATE: return page ? LEARNER_UI(Learner_GetLanguage(), RaticateDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RaticateDexPageOne);
    case NATIONAL_DEX_SPEAROW: return page ? LEARNER_UI(Learner_GetLanguage(), SpearowDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SpearowDexPageOne);
    case NATIONAL_DEX_FEAROW: return page ? LEARNER_UI(Learner_GetLanguage(), FearowDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), FearowDexPageOne);
    case NATIONAL_DEX_EKANS: return page ? LEARNER_UI(Learner_GetLanguage(), EkansDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), EkansDexPageOne);
    case NATIONAL_DEX_ARBOK: return page ? LEARNER_UI(Learner_GetLanguage(), ArbokDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ArbokDexPageOne);
    case NATIONAL_DEX_BULBASAUR: return page ? LEARNER_UI(Learner_GetLanguage(), BulbasaurDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BulbasaurDexPageOne);
    case NATIONAL_DEX_IVYSAUR: return page ? LEARNER_UI(Learner_GetLanguage(), IvysaurDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), IvysaurDexPageOne);
    case NATIONAL_DEX_VENUSAUR: return page ? LEARNER_UI(Learner_GetLanguage(), VenusaurDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), VenusaurDexPageOne);
    case NATIONAL_DEX_CHARMANDER: return page ? LEARNER_UI(Learner_GetLanguage(), CharmanderDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CharmanderDexPageOne);
    case NATIONAL_DEX_CHARMELEON: return page ? LEARNER_UI(Learner_GetLanguage(), CharmeleonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CharmeleonDexPageOne);
    case NATIONAL_DEX_CHARIZARD: return page ? LEARNER_UI(Learner_GetLanguage(), CharizardDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CharizardDexPageOne);
    case NATIONAL_DEX_SQUIRTLE: return page ? LEARNER_UI(Learner_GetLanguage(), SquirtleDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SquirtleDexPageOne);
    case NATIONAL_DEX_WARTORTLE: return page ? LEARNER_UI(Learner_GetLanguage(), WartortleDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WartortleDexPageOne);
    case NATIONAL_DEX_BLASTOISE: return page ? LEARNER_UI(Learner_GetLanguage(), BlastoiseDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BlastoiseDexPageOne);
    case NATIONAL_DEX_TREECKO: return page ? LEARNER_UI(Learner_GetLanguage(), TreeckoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TreeckoDexPageOne);
    case NATIONAL_DEX_TORCHIC: return page ? LEARNER_UI(Learner_GetLanguage(), TorchicDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TorchicDexPageOne);
    case NATIONAL_DEX_MUDKIP: return page ? LEARNER_UI(Learner_GetLanguage(), MudkipDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MudkipDexPageOne);
    case NATIONAL_DEX_POOCHYENA: return page ? LEARNER_UI(Learner_GetLanguage(), PoochyenaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PoochyenaDexPageOne);
    case NATIONAL_DEX_ZIGZAGOON: return page ? LEARNER_UI(Learner_GetLanguage(), ZigzagoonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ZigzagoonDexPageOne);
    case NATIONAL_DEX_WURMPLE: return page ? LEARNER_UI(Learner_GetLanguage(), WurmpleDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WurmpleDexPageOne);
    case NATIONAL_DEX_LOTAD: return page ? LEARNER_UI(Learner_GetLanguage(), LotadDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LotadDexPageOne);
    case NATIONAL_DEX_SEEDOT: return page ? LEARNER_UI(Learner_GetLanguage(), SeedotDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SeedotDexPageOne);
    case NATIONAL_DEX_RALTS: return page ? LEARNER_UI(Learner_GetLanguage(), RaltsDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RaltsDexPageOne);
    case NATIONAL_DEX_SURSKIT: return page ? LEARNER_UI(Learner_GetLanguage(), SurskitDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SurskitDexPageOne);
    case NATIONAL_DEX_TAILLOW: return page ? LEARNER_UI(Learner_GetLanguage(), TaillowDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TaillowDexPageOne);
    case NATIONAL_DEX_WINGULL: return page ? LEARNER_UI(Learner_GetLanguage(), WingullDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WingullDexPageOne);
    case NATIONAL_DEX_SHROOMISH: return page ? LEARNER_UI(Learner_GetLanguage(), ShroomishDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ShroomishDexPageOne);
    case NATIONAL_DEX_WHISMUR: return page ? LEARNER_UI(Learner_GetLanguage(), WhismurDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WhismurDexPageOne);
    case NATIONAL_DEX_SLAKOTH: return page ? LEARNER_UI(Learner_GetLanguage(), SlakothDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SlakothDexPageOne);
    case NATIONAL_DEX_NINCADA: return page ? LEARNER_UI(Learner_GetLanguage(), NincadaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NincadaDexPageOne);
    case NATIONAL_DEX_SKITTY: return page ? LEARNER_UI(Learner_GetLanguage(), SkittyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SkittyDexPageOne);
    case NATIONAL_DEX_SABLEYE: return page ? LEARNER_UI(Learner_GetLanguage(), SableyeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SableyeDexPageOne);
    case NATIONAL_DEX_ZANGOOSE: return page ? LEARNER_UI(Learner_GetLanguage(), ZangooseDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ZangooseDexPageOne);
    case NATIONAL_DEX_SEVIPER: return page ? LEARNER_UI(Learner_GetLanguage(), SeviperDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SeviperDexPageOne);
    case NATIONAL_DEX_BARBOACH: return page ? LEARNER_UI(Learner_GetLanguage(), BarboachDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BarboachDexPageOne);
    case NATIONAL_DEX_CORPHISH: return page ? LEARNER_UI(Learner_GetLanguage(), CorphishDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CorphishDexPageOne);
    case NATIONAL_DEX_BALTOY: return page ? LEARNER_UI(Learner_GetLanguage(), BaltoyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BaltoyDexPageOne);
    case NATIONAL_DEX_LILEEP: return page ? LEARNER_UI(Learner_GetLanguage(), LileepDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LileepDexPageOne);
    case NATIONAL_DEX_ANORITH: return page ? LEARNER_UI(Learner_GetLanguage(), AnorithDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), AnorithDexPageOne);
    case NATIONAL_DEX_FEEBAS: return page ? LEARNER_UI(Learner_GetLanguage(), FeebasDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), FeebasDexPageOne);
    case NATIONAL_DEX_CASTFORM: return page ? LEARNER_UI(Learner_GetLanguage(), CastformDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CastformDexPageOne);
    case NATIONAL_DEX_KECLEON: return page ? LEARNER_UI(Learner_GetLanguage(), KecleonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), KecleonDexPageOne);
    case NATIONAL_DEX_SHUPPET: return page ? LEARNER_UI(Learner_GetLanguage(), ShuppetDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ShuppetDexPageOne);
    case NATIONAL_DEX_DUSKULL: return page ? LEARNER_UI(Learner_GetLanguage(), DuskullDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DuskullDexPageOne);
    case NATIONAL_DEX_TROPIUS: return page ? LEARNER_UI(Learner_GetLanguage(), TropiusDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TropiusDexPageOne);
    case NATIONAL_DEX_CHIMECHO: return page ? LEARNER_UI(Learner_GetLanguage(), ChimechoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ChimechoDexPageOne);
    case NATIONAL_DEX_ABSOL: return page ? LEARNER_UI(Learner_GetLanguage(), AbsolDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), AbsolDexPageOne);
    case NATIONAL_DEX_WYNAUT: return page ? LEARNER_UI(Learner_GetLanguage(), WynautDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WynautDexPageOne);
    case NATIONAL_DEX_SNORUNT: return page ? LEARNER_UI(Learner_GetLanguage(), SnoruntDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SnoruntDexPageOne);
    case NATIONAL_DEX_SPHEAL: return page ? LEARNER_UI(Learner_GetLanguage(), SphealDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SphealDexPageOne);
    case NATIONAL_DEX_CLAMPERL: return page ? LEARNER_UI(Learner_GetLanguage(), ClamperlDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ClamperlDexPageOne);
    case NATIONAL_DEX_BAGON: return page ? LEARNER_UI(Learner_GetLanguage(), BagonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BagonDexPageOne);
    case NATIONAL_DEX_MAKUHITA: return page ? LEARNER_UI(Learner_GetLanguage(), MakuhitaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MakuhitaDexPageOne);
    case NATIONAL_DEX_ARON: return page ? LEARNER_UI(Learner_GetLanguage(), AronDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), AronDexPageOne);
    case NATIONAL_DEX_MEDITITE: return page ? LEARNER_UI(Learner_GetLanguage(), MedititeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MedititeDexPageOne);
    case NATIONAL_DEX_ELECTRIKE: return page ? LEARNER_UI(Learner_GetLanguage(), ElectrikeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ElectrikeDexPageOne);
    case NATIONAL_DEX_PLUSLE: return page ? LEARNER_UI(Learner_GetLanguage(), PlusleDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PlusleDexPageOne);
    case NATIONAL_DEX_MINUN: return page ? LEARNER_UI(Learner_GetLanguage(), MinunDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MinunDexPageOne);
    case NATIONAL_DEX_ROSELIA: return page ? LEARNER_UI(Learner_GetLanguage(), RoseliaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RoseliaDexPageOne);
    case NATIONAL_DEX_GULPIN: return page ? LEARNER_UI(Learner_GetLanguage(), GulpinDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GulpinDexPageOne);
    case NATIONAL_DEX_NUMEL: return page ? LEARNER_UI(Learner_GetLanguage(), NumelDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NumelDexPageOne);
    case NATIONAL_DEX_SPOINK: return page ? LEARNER_UI(Learner_GetLanguage(), SpoinkDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SpoinkDexPageOne);
    case NATIONAL_DEX_TRAPINCH: return page ? LEARNER_UI(Learner_GetLanguage(), TrapinchDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TrapinchDexPageOne);
    case NATIONAL_DEX_SWABLU: return page ? LEARNER_UI(Learner_GetLanguage(), SwabluDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SwabluDexPageOne);
    case NATIONAL_DEX_GROVYLE: return page ? LEARNER_UI(Learner_GetLanguage(), GrovyleDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GrovyleDexPageOne);
    case NATIONAL_DEX_SCEPTILE: return page ? LEARNER_UI(Learner_GetLanguage(), SceptileDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SceptileDexPageOne);
    case NATIONAL_DEX_COMBUSKEN: return page ? LEARNER_UI(Learner_GetLanguage(), CombuskenDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CombuskenDexPageOne);
    case NATIONAL_DEX_BLAZIKEN: return page ? LEARNER_UI(Learner_GetLanguage(), BlazikenDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BlazikenDexPageOne);
    case NATIONAL_DEX_MARSHTOMP: return page ? LEARNER_UI(Learner_GetLanguage(), MarshtompDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MarshtompDexPageOne);
    case NATIONAL_DEX_SWAMPERT: return page ? LEARNER_UI(Learner_GetLanguage(), SwampertDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SwampertDexPageOne);
    case NATIONAL_DEX_MIGHTYENA: return page ? LEARNER_UI(Learner_GetLanguage(), MightyenaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MightyenaDexPageOne);
    case NATIONAL_DEX_LINOONE: return page ? LEARNER_UI(Learner_GetLanguage(), LinooneDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LinooneDexPageOne);
    case NATIONAL_DEX_SILCOON: return page ? LEARNER_UI(Learner_GetLanguage(), SilcoonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SilcoonDexPageOne);
    case NATIONAL_DEX_BEAUTIFLY: return page ? LEARNER_UI(Learner_GetLanguage(), BeautiflyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BeautiflyDexPageOne);
    case NATIONAL_DEX_CASCOON: return page ? LEARNER_UI(Learner_GetLanguage(), CascoonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CascoonDexPageOne);
    case NATIONAL_DEX_DUSTOX: return page ? LEARNER_UI(Learner_GetLanguage(), DustoxDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DustoxDexPageOne);
    case NATIONAL_DEX_LOMBRE: return page ? LEARNER_UI(Learner_GetLanguage(), LombreDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LombreDexPageOne);
    case NATIONAL_DEX_LUDICOLO: return page ? LEARNER_UI(Learner_GetLanguage(), LudicoloDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LudicoloDexPageOne);
    case NATIONAL_DEX_NUZLEAF: return page ? LEARNER_UI(Learner_GetLanguage(), NuzleafDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NuzleafDexPageOne);
    case NATIONAL_DEX_SHIFTRY: return page ? LEARNER_UI(Learner_GetLanguage(), ShiftryDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ShiftryDexPageOne);
    case NATIONAL_DEX_KIRLIA: return page ? LEARNER_UI(Learner_GetLanguage(), KirliaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), KirliaDexPageOne);
    case NATIONAL_DEX_GARDEVOIR: return page ? LEARNER_UI(Learner_GetLanguage(), GardevoirDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GardevoirDexPageOne);
    case NATIONAL_DEX_MASQUERAIN: return page ? LEARNER_UI(Learner_GetLanguage(), MasquerainDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MasquerainDexPageOne);
    case NATIONAL_DEX_SWELLOW: return page ? LEARNER_UI(Learner_GetLanguage(), SwellowDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SwellowDexPageOne);
    case NATIONAL_DEX_PELIPPER: return page ? LEARNER_UI(Learner_GetLanguage(), PelipperDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PelipperDexPageOne);
    case NATIONAL_DEX_BRELOOM: return page ? LEARNER_UI(Learner_GetLanguage(), BreloomDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BreloomDexPageOne);
    case NATIONAL_DEX_LOUDRED: return page ? LEARNER_UI(Learner_GetLanguage(), LoudredDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LoudredDexPageOne);
    case NATIONAL_DEX_EXPLOUD: return page ? LEARNER_UI(Learner_GetLanguage(), ExploudDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ExploudDexPageOne);
    case NATIONAL_DEX_HARIYAMA: return page ? LEARNER_UI(Learner_GetLanguage(), HariyamaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HariyamaDexPageOne);
    case NATIONAL_DEX_LAIRON: return page ? LEARNER_UI(Learner_GetLanguage(), LaironDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LaironDexPageOne);
    case NATIONAL_DEX_AGGRON: return page ? LEARNER_UI(Learner_GetLanguage(), AggronDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), AggronDexPageOne);
    case NATIONAL_DEX_MEDICHAM: return page ? LEARNER_UI(Learner_GetLanguage(), MedichamDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MedichamDexPageOne);
    case NATIONAL_DEX_MANECTRIC: return page ? LEARNER_UI(Learner_GetLanguage(), ManectricDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ManectricDexPageOne);
    case NATIONAL_DEX_SWALOT: return page ? LEARNER_UI(Learner_GetLanguage(), SwalotDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SwalotDexPageOne);
    case NATIONAL_DEX_CAMERUPT: return page ? LEARNER_UI(Learner_GetLanguage(), CameruptDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CameruptDexPageOne);
    case NATIONAL_DEX_GRUMPIG: return page ? LEARNER_UI(Learner_GetLanguage(), GrumpigDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GrumpigDexPageOne);
    case NATIONAL_DEX_VIBRAVA: return page ? LEARNER_UI(Learner_GetLanguage(), VibravaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), VibravaDexPageOne);
    case NATIONAL_DEX_FLYGON: return page ? LEARNER_UI(Learner_GetLanguage(), FlygonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), FlygonDexPageOne);
    case NATIONAL_DEX_ALTARIA: return page ? LEARNER_UI(Learner_GetLanguage(), AltariaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), AltariaDexPageOne);
    case NATIONAL_DEX_GLALIE: return page ? LEARNER_UI(Learner_GetLanguage(), GlalieDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GlalieDexPageOne);
    case NATIONAL_DEX_WALREIN: return page ? LEARNER_UI(Learner_GetLanguage(), WalreinDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WalreinDexPageOne);
    case NATIONAL_DEX_HUNTAIL: return page ? LEARNER_UI(Learner_GetLanguage(), HuntailDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HuntailDexPageOne);
    case NATIONAL_DEX_GOREBYSS: return page ? LEARNER_UI(Learner_GetLanguage(), GorebyssDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GorebyssDexPageOne);
    case NATIONAL_DEX_SHELGON: return page ? LEARNER_UI(Learner_GetLanguage(), ShelgonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ShelgonDexPageOne);
    case NATIONAL_DEX_SALAMENCE: return page ? LEARNER_UI(Learner_GetLanguage(), SalamenceDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SalamenceDexPageOne);
    case NATIONAL_DEX_CRADILY: return page ? LEARNER_UI(Learner_GetLanguage(), CradilyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CradilyDexPageOne);
    case NATIONAL_DEX_ARMALDO: return page ? LEARNER_UI(Learner_GetLanguage(), ArmaldoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ArmaldoDexPageOne);
    case NATIONAL_DEX_BANETTE: return page ? LEARNER_UI(Learner_GetLanguage(), BanetteDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BanetteDexPageOne);
    case NATIONAL_DEX_DUSCLOPS: return page ? LEARNER_UI(Learner_GetLanguage(), DusclopsDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DusclopsDexPageOne);
    case NATIONAL_DEX_METANG: return page ? LEARNER_UI(Learner_GetLanguage(), MetangDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MetangDexPageOne);
    case NATIONAL_DEX_METAGROSS: return page ? LEARNER_UI(Learner_GetLanguage(), MetagrossDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MetagrossDexPageOne);
    case NATIONAL_DEX_REGIROCK: return page ? LEARNER_UI(Learner_GetLanguage(), RegirockDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RegirockDexPageOne);
    case NATIONAL_DEX_REGICE: return page ? LEARNER_UI(Learner_GetLanguage(), RegiceDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RegiceDexPageOne);
    case NATIONAL_DEX_REGISTEEL: return page ? LEARNER_UI(Learner_GetLanguage(), RegisteelDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RegisteelDexPageOne);
    case NATIONAL_DEX_LATIAS: return page ? LEARNER_UI(Learner_GetLanguage(), LatiasDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LatiasDexPageOne);
    case NATIONAL_DEX_LATIOS: return page ? LEARNER_UI(Learner_GetLanguage(), LatiosDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LatiosDexPageOne);
    case NATIONAL_DEX_KYOGRE: return page ? LEARNER_UI(Learner_GetLanguage(), KyogreDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), KyogreDexPageOne);
    case NATIONAL_DEX_RAYQUAZA: return page ? LEARNER_UI(Learner_GetLanguage(), RayquazaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RayquazaDexPageOne);
    case NATIONAL_DEX_BELDUM: return page ? LEARNER_UI(Learner_GetLanguage(), BeldumDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BeldumDexPageOne);
    case NATIONAL_DEX_MAWILE: return page ? LEARNER_UI(Learner_GetLanguage(), MawileDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MawileDexPageOne);
    case NATIONAL_DEX_TORKOAL: return page ? LEARNER_UI(Learner_GetLanguage(), TorkoalDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TorkoalDexPageOne);
    case NATIONAL_DEX_SPINDA: return page ? LEARNER_UI(Learner_GetLanguage(), SpindaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SpindaDexPageOne);
    case NATIONAL_DEX_CACNEA: return page ? LEARNER_UI(Learner_GetLanguage(), CacneaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CacneaDexPageOne);
    case NATIONAL_DEX_CACTURNE: return page ? LEARNER_UI(Learner_GetLanguage(), CacturneDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CacturneDexPageOne);
    case NATIONAL_DEX_LUNATONE: return page ? LEARNER_UI(Learner_GetLanguage(), LunatoneDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LunatoneDexPageOne);
    case NATIONAL_DEX_SOLROCK: return page ? LEARNER_UI(Learner_GetLanguage(), SolrockDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SolrockDexPageOne);
    case NATIONAL_DEX_GROUDON: return page ? LEARNER_UI(Learner_GetLanguage(), GroudonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GroudonDexPageOne);
    case NATIONAL_DEX_JIRACHI: return page ? LEARNER_UI(Learner_GetLanguage(), JirachiDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), JirachiDexPageOne);
    case NATIONAL_DEX_DEOXYS: return page ? LEARNER_UI(Learner_GetLanguage(), DeoxysDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DeoxysDexPageOne);
    case NATIONAL_DEX_VIGOROTH: return page ? LEARNER_UI(Learner_GetLanguage(), VigorothDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), VigorothDexPageOne);
    case NATIONAL_DEX_SLAKING: return page ? LEARNER_UI(Learner_GetLanguage(), SlakingDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SlakingDexPageOne);
    case NATIONAL_DEX_ABRA: return page ? LEARNER_UI(Learner_GetLanguage(), AbraDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), AbraDexPageOne);
    case NATIONAL_DEX_KADABRA: return page ? LEARNER_UI(Learner_GetLanguage(), KadabraDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), KadabraDexPageOne);
    case NATIONAL_DEX_ALAKAZAM: return page ? LEARNER_UI(Learner_GetLanguage(), AlakazamDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), AlakazamDexPageOne);
    case NATIONAL_DEX_NINJASK: return page ? LEARNER_UI(Learner_GetLanguage(), NinjaskDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NinjaskDexPageOne);
    case NATIONAL_DEX_SHEDINJA: return page ? LEARNER_UI(Learner_GetLanguage(), ShedinjaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ShedinjaDexPageOne);
    case NATIONAL_DEX_GOLDEEN: return page ? LEARNER_UI(Learner_GetLanguage(), GoldeenDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GoldeenDexPageOne);
    case NATIONAL_DEX_SEAKING: return page ? LEARNER_UI(Learner_GetLanguage(), SeakingDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SeakingDexPageOne);
    case NATIONAL_DEX_MAGIKARP: return page ? LEARNER_UI(Learner_GetLanguage(), MagikarpDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MagikarpDexPageOne);
    case NATIONAL_DEX_GYARADOS: return page ? LEARNER_UI(Learner_GetLanguage(), GyaradosDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GyaradosDexPageOne);
    case NATIONAL_DEX_AZURILL: return page ? LEARNER_UI(Learner_GetLanguage(), AzurillDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), AzurillDexPageOne);
    case NATIONAL_DEX_MARILL: return page ? LEARNER_UI(Learner_GetLanguage(), MarillDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MarillDexPageOne);
    case NATIONAL_DEX_AZUMARILL: return page ? LEARNER_UI(Learner_GetLanguage(), AzumarillDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), AzumarillDexPageOne);
    case NATIONAL_DEX_GEODUDE: return page ? LEARNER_UI(Learner_GetLanguage(), GeodudeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GeodudeDexPageOne);
    case NATIONAL_DEX_GRAVELER: return page ? LEARNER_UI(Learner_GetLanguage(), GravelerDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GravelerDexPageOne);
    case NATIONAL_DEX_GOLEM: return page ? LEARNER_UI(Learner_GetLanguage(), GolemDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GolemDexPageOne);
    case NATIONAL_DEX_NOSEPASS: return page ? LEARNER_UI(Learner_GetLanguage(), NosepassDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NosepassDexPageOne);
    case NATIONAL_DEX_DELCATTY: return page ? LEARNER_UI(Learner_GetLanguage(), DelcattyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DelcattyDexPageOne);
    case NATIONAL_DEX_ZUBAT: return page ? LEARNER_UI(Learner_GetLanguage(), ZubatDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ZubatDexPageOne);
    case NATIONAL_DEX_GOLBAT: return page ? LEARNER_UI(Learner_GetLanguage(), GolbatDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GolbatDexPageOne);
    case NATIONAL_DEX_CROBAT: return page ? LEARNER_UI(Learner_GetLanguage(), CrobatDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CrobatDexPageOne);
    case NATIONAL_DEX_TENTACOOL: return page ? LEARNER_UI(Learner_GetLanguage(), TentacoolDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TentacoolDexPageOne);
    case NATIONAL_DEX_TENTACRUEL: return page ? LEARNER_UI(Learner_GetLanguage(), TentacruelDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), TentacruelDexPageOne);
    case NATIONAL_DEX_MACHOP: return page ? LEARNER_UI(Learner_GetLanguage(), MachopDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MachopDexPageOne);
    case NATIONAL_DEX_MACHOKE: return page ? LEARNER_UI(Learner_GetLanguage(), MachokeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MachokeDexPageOne);
    case NATIONAL_DEX_MACHAMP: return page ? LEARNER_UI(Learner_GetLanguage(), MachampDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MachampDexPageOne);
    case NATIONAL_DEX_MAGNEMITE: return page ? LEARNER_UI(Learner_GetLanguage(), MagnemiteDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MagnemiteDexPageOne);
    case NATIONAL_DEX_MAGNETON: return page ? LEARNER_UI(Learner_GetLanguage(), MagnetonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MagnetonDexPageOne);
    case NATIONAL_DEX_VOLTORB: return page ? LEARNER_UI(Learner_GetLanguage(), VoltorbDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), VoltorbDexPageOne);
    case NATIONAL_DEX_ELECTRODE: return page ? LEARNER_UI(Learner_GetLanguage(), ElectrodeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ElectrodeDexPageOne);
    case NATIONAL_DEX_VOLBEAT: return page ? LEARNER_UI(Learner_GetLanguage(), VolbeatDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), VolbeatDexPageOne);
    case NATIONAL_DEX_ILLUMISE: return page ? LEARNER_UI(Learner_GetLanguage(), IllumiseDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), IllumiseDexPageOne);
    case NATIONAL_DEX_ODDISH: return page ? LEARNER_UI(Learner_GetLanguage(), OddishDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), OddishDexPageOne);
    case NATIONAL_DEX_GLOOM: return page ? LEARNER_UI(Learner_GetLanguage(), GloomDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GloomDexPageOne);
    case NATIONAL_DEX_VILEPLUME: return page ? LEARNER_UI(Learner_GetLanguage(), VileplumeDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), VileplumeDexPageOne);
    case NATIONAL_DEX_BELLOSSOM: return page ? LEARNER_UI(Learner_GetLanguage(), BellossomDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), BellossomDexPageOne);
    case NATIONAL_DEX_DODUO: return page ? LEARNER_UI(Learner_GetLanguage(), DoduoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DoduoDexPageOne);
    case NATIONAL_DEX_DODRIO: return page ? LEARNER_UI(Learner_GetLanguage(), DodrioDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DodrioDexPageOne);
    case NATIONAL_DEX_CARVANHA: return page ? LEARNER_UI(Learner_GetLanguage(), CarvanhaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CarvanhaDexPageOne);
    case NATIONAL_DEX_SHARPEDO: return page ? LEARNER_UI(Learner_GetLanguage(), SharpedoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SharpedoDexPageOne);
    case NATIONAL_DEX_WAILMER: return page ? LEARNER_UI(Learner_GetLanguage(), WailmerDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WailmerDexPageOne);
    case NATIONAL_DEX_WAILORD: return page ? LEARNER_UI(Learner_GetLanguage(), WailordDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WailordDexPageOne);
    case NATIONAL_DEX_SLUGMA: return page ? LEARNER_UI(Learner_GetLanguage(), SlugmaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SlugmaDexPageOne);
    case NATIONAL_DEX_MAGCARGO: return page ? LEARNER_UI(Learner_GetLanguage(), MagcargoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MagcargoDexPageOne);
    case NATIONAL_DEX_GRIMER: return page ? LEARNER_UI(Learner_GetLanguage(), GrimerDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GrimerDexPageOne);
    case NATIONAL_DEX_MUK: return page ? LEARNER_UI(Learner_GetLanguage(), MukDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MukDexPageOne);
    case NATIONAL_DEX_KOFFING: return page ? LEARNER_UI(Learner_GetLanguage(), KoffingDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), KoffingDexPageOne);
    case NATIONAL_DEX_WEEZING: return page ? LEARNER_UI(Learner_GetLanguage(), WeezingDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WeezingDexPageOne);
    case NATIONAL_DEX_SANDSHREW: return page ? LEARNER_UI(Learner_GetLanguage(), SandshrewDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SandshrewDexPageOne);
    case NATIONAL_DEX_SANDSLASH: return page ? LEARNER_UI(Learner_GetLanguage(), SandslashDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SandslashDexPageOne);
    case NATIONAL_DEX_SKARMORY: return page ? LEARNER_UI(Learner_GetLanguage(), SkarmoryDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SkarmoryDexPageOne);
    case NATIONAL_DEX_WHISCASH: return page ? LEARNER_UI(Learner_GetLanguage(), WhiscashDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WhiscashDexPageOne);
    case NATIONAL_DEX_CRAWDAUNT: return page ? LEARNER_UI(Learner_GetLanguage(), CrawdauntDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CrawdauntDexPageOne);
    case NATIONAL_DEX_CLAYDOL: return page ? LEARNER_UI(Learner_GetLanguage(), ClaydolDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ClaydolDexPageOne);
    case NATIONAL_DEX_IGGLYBUFF: return page ? LEARNER_UI(Learner_GetLanguage(), IgglybuffDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), IgglybuffDexPageOne);
    case NATIONAL_DEX_JIGGLYPUFF: return page ? LEARNER_UI(Learner_GetLanguage(), JigglypuffDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), JigglypuffDexPageOne);
    case NATIONAL_DEX_WIGGLYTUFF: return page ? LEARNER_UI(Learner_GetLanguage(), WigglytuffDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WigglytuffDexPageOne);
    case NATIONAL_DEX_MILOTIC: return page ? LEARNER_UI(Learner_GetLanguage(), MiloticDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), MiloticDexPageOne);
    case NATIONAL_DEX_STARYU: return page ? LEARNER_UI(Learner_GetLanguage(), StaryuDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), StaryuDexPageOne);
    case NATIONAL_DEX_STARMIE: return page ? LEARNER_UI(Learner_GetLanguage(), StarmieDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), StarmieDexPageOne);
    case NATIONAL_DEX_VULPIX: return page ? LEARNER_UI(Learner_GetLanguage(), VulpixDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), VulpixDexPageOne);
    case NATIONAL_DEX_NINETALES: return page ? LEARNER_UI(Learner_GetLanguage(), NinetalesDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NinetalesDexPageOne);
    case NATIONAL_DEX_PICHU: return page ? LEARNER_UI(Learner_GetLanguage(), PichuDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PichuDexPageOne);
    case NATIONAL_DEX_PIKACHU: return page ? LEARNER_UI(Learner_GetLanguage(), PikachuDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PikachuDexPageOne);
    case NATIONAL_DEX_RAICHU: return page ? LEARNER_UI(Learner_GetLanguage(), RaichuDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RaichuDexPageOne);
    case NATIONAL_DEX_PSYDUCK: return page ? LEARNER_UI(Learner_GetLanguage(), PsyduckDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PsyduckDexPageOne);
    case NATIONAL_DEX_GOLDUCK: return page ? LEARNER_UI(Learner_GetLanguage(), GolduckDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GolduckDexPageOne);
    case NATIONAL_DEX_WOBBUFFET: return page ? LEARNER_UI(Learner_GetLanguage(), WobbuffetDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), WobbuffetDexPageOne);
    case NATIONAL_DEX_NATU: return page ? LEARNER_UI(Learner_GetLanguage(), NatuDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), NatuDexPageOne);
    case NATIONAL_DEX_XATU: return page ? LEARNER_UI(Learner_GetLanguage(), XatuDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), XatuDexPageOne);
    case NATIONAL_DEX_GIRAFARIG: return page ? LEARNER_UI(Learner_GetLanguage(), GirafarigDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), GirafarigDexPageOne);
    case NATIONAL_DEX_PHANPY: return page ? LEARNER_UI(Learner_GetLanguage(), PhanpyDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PhanpyDexPageOne);
    case NATIONAL_DEX_DONPHAN: return page ? LEARNER_UI(Learner_GetLanguage(), DonphanDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), DonphanDexPageOne);
    case NATIONAL_DEX_PINSIR: return page ? LEARNER_UI(Learner_GetLanguage(), PinsirDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), PinsirDexPageOne);
    case NATIONAL_DEX_HERACROSS: return page ? LEARNER_UI(Learner_GetLanguage(), HeracrossDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HeracrossDexPageOne);
    case NATIONAL_DEX_RHYHORN: return page ? LEARNER_UI(Learner_GetLanguage(), RhyhornDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RhyhornDexPageOne);
    case NATIONAL_DEX_RHYDON: return page ? LEARNER_UI(Learner_GetLanguage(), RhydonDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RhydonDexPageOne);
    case NATIONAL_DEX_SEALEO: return page ? LEARNER_UI(Learner_GetLanguage(), SealeoDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SealeoDexPageOne);
    case NATIONAL_DEX_RELICANTH: return page ? LEARNER_UI(Learner_GetLanguage(), RelicanthDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), RelicanthDexPageOne);
    case NATIONAL_DEX_CORSOLA: return page ? LEARNER_UI(Learner_GetLanguage(), CorsolaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), CorsolaDexPageOne);
    case NATIONAL_DEX_CHINCHOU: return page ? LEARNER_UI(Learner_GetLanguage(), ChinchouDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), ChinchouDexPageOne);
    case NATIONAL_DEX_LANTURN: return page ? LEARNER_UI(Learner_GetLanguage(), LanturnDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LanturnDexPageOne);
    case NATIONAL_DEX_LUVDISC: return page ? LEARNER_UI(Learner_GetLanguage(), LuvdiscDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), LuvdiscDexPageOne);
    case NATIONAL_DEX_HORSEA: return page ? LEARNER_UI(Learner_GetLanguage(), HorseaDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), HorseaDexPageOne);
    case NATIONAL_DEX_SEADRA: return page ? LEARNER_UI(Learner_GetLanguage(), SeadraDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), SeadraDexPageOne);
    case NATIONAL_DEX_KINGDRA: return page ? LEARNER_UI(Learner_GetLanguage(), KingdraDexPageTwo) : LEARNER_UI(Learner_GetLanguage(), KingdraDexPageOne);
    default: return fallback;
    }
}
#endif

static u8 PrintEntryScreenSpeciesName(u16 num, u8 b, u8 c)
{
    u8 str[11];
    u8 i;

    for (i = 0; i < 11; i++)
        str[i] = EOS;
#if LEARNER_DEMO
    {
        const u8 *translated = LearnerDexSpeciesName(num, NULL);
        if (translated)
        {
            Menu_PrintText(translated, b, c);
            return StringLength(translated);
        }
    }
#endif
    num = NationalPokedexNumToSpecies(num);
    if (num)
    {
        for (i = 0; gSpeciesNames[num][i] != EOS && i < 10; i++)
            str[i] = gSpeciesNames[num][i];
    }
    else
    {
        for (i = 0; i < 10; i++)
            str[i] = 0xAE;
    }
    Menu_PrintText(str, b, c);
    return i;
}

static u8 PrintCryScreenSpeciesName(u16 num, u8 b, u8 c, u8 d)
{
    u8 str[40];
    u8 *end;
    u8 i;

    end = StringCopy(str, sText_ClearTo0);
    str[2] = d;
#if LEARNER_DEMO
    {
        const u8 *translated = LearnerDexSpeciesName(num, NULL);
        if (translated)
        {
            u8 *nameEnd = StringCopy(end, translated);
            Menu_PrintText(str, b, c);
            return nameEnd - end;
        }
    }
#endif
    num = NationalPokedexNumToSpecies(num);
    switch (num)
    {
    default:
        for (i = 0; gSpeciesNames[num][i] != EOS && i < 10; i++)
            end[i] = gSpeciesNames[num][i];
        break;
    case 0:
        for (i = 0; i < 10; i++)
            end[i] = 0xAE;
        break;
    }
    end[i] = EOS;
    Menu_PrintText(str, b, c);
    return i;
}

static void UnusedPrintMonName(const u8 *name, u8 left, u8 top)
{
    u8 str[32];
    u8 i;
#if ENGLISH
    u8 j;
#endif

#if LEARNER_DEMO
    // Learner strings begin and end with font controls. Do not count those
    // invisible bytes against the stock eleven-character category limit.
    // Twenty-three bytes leaves room for the appended "POKéMON" text.
    for (i = 0; name[i] != EOS && i < 23; i++)
#else
    for (i = 0; name[i] != EOS && i < 11; i++)
#endif
        str[i] = name[i];
#if ENGLISH
    for (j = 0; gDexText_UnknownPoke[j] == CHAR_QUESTION_MARK || gDexText_UnknownPoke[j] == CHAR_SPACE; j++)
        ;
    j--;
    while (gDexText_UnknownPoke[j] != EOS)
        str[i++] = gDexText_UnknownPoke[j++];
#endif
    str[i] = EOS;
    MenuPrint_AlignedToRightOfReferenceString(str, left, top, gDexText_UnknownPoke);
}

#if ENGLISH
void UnusedPrintDecimalNum(u16 a, u8 left, u8 top)
{
    u8 str[6];
    bool8 outputted = FALSE;
    u8 result;

    result = a / 1000;
    if (result == 0)
    {
        str[0] = CHAR_SPACE;
        outputted = FALSE;
    }
    else
    {
        str[0] = CHAR_0 + result;
        outputted = TRUE;
    }

    result = (a % 1000) / 100;
    if (result == 0 && !outputted)
    {
        str[1] = CHAR_SPACE;
        outputted = FALSE;
    }
    else
    {
        str[1] = CHAR_0 + result;
        outputted = TRUE;
    }

    str[2] = CHAR_0 + ((a % 1000) % 100) / 10;
    str[3] = CHAR_PERIOD;
    str[4] = CHAR_0 + ((a % 1000) % 100) % 10;
    str[5] = EOS;
    Menu_PrintText(str, left, top);
}
#elif GERMAN
void UnusedPrintDecimalNum(u16 arg0, u8 left, u8 top) {
    u8 buffer[8];
    int offset;
    u8 result;

    u8 r6 = 0;
    offset = 0;


    buffer[r6++] = 0xFC;
    buffer[r6++] = 0x13;
    r6++;

    result = (arg0 / 1000);
    if (result == 0)
    {
        offset = 6;
    }
    else
    {
        buffer[r6++] = result + CHAR_0;
    }


    result = (arg0 % 1000) / 100;

    if (result == 0 && offset != 0)
    {
        offset += 6;
    }
    else
    {
        buffer[r6++] = result + CHAR_0;
    }

    buffer[r6++] = (((arg0 % 1000) % 100) / 10) + CHAR_0;
    buffer[r6++] = CHAR_COMMA;
    buffer[r6++] = (((arg0 % 1000) % 100) % 10) + CHAR_0;

    buffer[r6++] = EOS;
    buffer[2] = offset;
    Menu_PrintText(buffer, left, top);
}
#endif

#if LEARNER_DEMO
static void PrintLearnerDexMetric(u16 value, bool8 known, const u8 *unit, u8 row)
{
    u8 text[24];
    u8 *end;

    if (known)
    {
        end = ConvertIntToDecimalStringN(text, value / 10, STR_CONV_MODE_LEFT_ALIGN, 4);
        *end++ = CHAR_COMMA;
        *end++ = CHAR_0 + value % 10;
    }
    else
    {
        end = text;
        *end++ = CHAR_QUESTION_MARK;
        *end++ = CHAR_COMMA;
        *end++ = CHAR_QUESTION_MARK;
    }
    *end++ = CHAR_SPACE;
    StringCopy(end, unit);
    Menu_PrintText(text, 17, row);
}

static void PrintLearnerDexMeasurements(u16 dexNum, bool8 owned)
{
    u8 language = Learner_GetLanguage();
    volatile u16 *detail = (volatile u16 *)(BG_VRAM + 0x7800);
    u8 row;

    if (language < 1 || language > 2)
    {
        Menu_PrintText(gDexText_UnknownHeight, 16, 7);
        Menu_PrintText(gDexText_UnknownWeight, 16, 9);
        if (owned)
        {
            sub_8091458(gPokedexEntries[dexNum].height, 16, 7);
            sub_8091564(gPokedexEntries[dexNum].weight, 16, 9);
        }
        return;
    }

    // The detail tilemap has English labels baked into columns 13 and 14.
    // The next column has the matching white fill and border for each row.
    for (row = 7; row <= 10; row++)
    {
        u16 offset = row * 32;
        detail[offset + 13] = detail[offset + 15];
        detail[offset + 14] = detail[offset + 15];
    }
    Menu_PrintText(LEARNER_UI(language, DexHeightShort), 13, 7);
    Menu_PrintText(LEARNER_UI(language, DexWeightShort), 13, 9);
    PrintLearnerDexMetric(gPokedexEntries[dexNum].height, owned, LEARNER_UI(language, DexMetreUnit), 7);
    PrintLearnerDexMetric(gPokedexEntries[dexNum].weight, owned, LEARNER_UI(language, DexKilogramUnit), 9);
}
#endif

#ifdef UNITS_IMPERIAL
#define CHAR_PRIME (0xB4)
#define CHAR_DOUBLE_PRIME (0xB2)
static void sub_8091458(u16 height, u8 left, u8 top)
{
    u8 buffer[16];
    u32 inches, feet;
    u8 i = 0;

    inches = (height * 10000) / 254;
    if (inches % 10 >= 5)
        inches += 10;
    feet = inches / 120;
    inches = (inches - (feet * 120)) / 10;

    buffer[i++] = EXT_CTRL_CODE_BEGIN;
    buffer[i++] = 0x13;
    if (feet / 10 == 0)
    {
        buffer[i++] = 18;
        buffer[i++] = feet + CHAR_0;
    }
    else
    {
        buffer[i++] = 12;
        buffer[i++] = feet / 10 + CHAR_0;
        buffer[i++] = (feet % 10) + CHAR_0;
    }
    buffer[i++] = CHAR_PRIME;
    buffer[i++] = (inches / 10) + CHAR_0;
    buffer[i++] = (inches % 10) + CHAR_0;
    buffer[i++] = CHAR_DOUBLE_PRIME;
    buffer[i++] = EOS;
    Menu_PrintText(buffer, left, top);
}
#else
static void sub_8091458(u16 height, u8 left, u8 top)
{
    UnusedPrintDecimalNum(height, left, top);
}
#endif

#ifdef UNITS_IMPERIAL
static void sub_8091564(u16 weight, u8 left, u8 top)
{
    u8 buffer[16];
    u32 lbs;
    u8 i = 0;
    bool8 output;

    lbs = (weight * 100000) / 4536;
    if (lbs % 10 >= 5)
        lbs += 10;
    output = FALSE;

    buffer[i] = (lbs / 100000) + CHAR_0;
    if (buffer[i] == CHAR_0 && output == FALSE)
    {
        buffer[i++] = CHAR_SPACE;
        buffer[i++] = CHAR_SPACE;
    }
    else
    {
        output = TRUE;
        i++;
    }

    lbs = (lbs % 100000);
    buffer[i] = (lbs / 10000) + CHAR_0;
    if (buffer[i] == CHAR_0 && output == FALSE)
    {
        buffer[i++] = CHAR_SPACE;
        buffer[i++] = CHAR_SPACE;
    }
    else
    {
        output = TRUE;
        i++;
    }

    lbs = (lbs % 10000);
    buffer[i] = (lbs / 1000) + CHAR_0;
    if (buffer[i] == CHAR_0 && output == FALSE)
    {
        buffer[i++] = CHAR_SPACE;
        buffer[i++] = CHAR_SPACE;
    }
    else
    {
        output = TRUE;
        i++;
    }
    lbs = (lbs % 1000);
    buffer[i++] = (lbs / 100) + CHAR_0;
    lbs = (lbs % 100);
    buffer[i++] = CHAR_PERIOD;
    buffer[i++] = (lbs / 10) + CHAR_0;
    buffer[i++] = CHAR_SPACE;
    buffer[i++] = CHAR_l;
    buffer[i++] = CHAR_b;
    buffer[i++] = CHAR_s;
    buffer[i++] = CHAR_PERIOD;
    buffer[i++] = EOS;
    Menu_PrintText(buffer, left, top);
}
#else
static void sub_8091564(u16 arg0, u8 left, u8 top)
{
    UnusedPrintDecimalNum(arg0, left, top);
}
#endif

void PrintFootprint(u16 num, u16 b, u16 c)
{
    u8 arr[0x80];
    u16 i, j, r7;
    const u8 *r12;
    u8 r3, r1;

    r12 = (const u8*)sMonFootprintTable[NationalPokedexNumToSpecies(num)];
    r7 = 0;
    for (i = 0; i < 32; i++)
    {
        r3 = r12[i];
        for (j = 0; j < 4; j++)
        {
            r1 = 0;
            if (r3 & (1 << (j * 2)))
                r1 |= 0x01;
            if (r3 & (2 << (j * 2)))
                r1 |= 0x10;

            arr[r7] = r1;
            r7++;
        }
    }
    CpuCopy16((void*)arr, (void *)(BG_VRAM + b * 0x4000 + c * 0x20), 0x80);
}

static void sub_80C0DC0(u16 a, u16 b)
{
    *(u16 *)(BG_VRAM + a * 0x800 + 0x232) = 0xF000 + b + 0;
    *(u16 *)(BG_VRAM + a * 0x800 + 0x234) = 0xF000 + b + 1;
    *(u16 *)(BG_VRAM + a * 0x800+ 0x272) = 0xF000 + b + 2;
    *(u16 *)(BG_VRAM + a * 0x800 + 0x274) = 0xF000 + b + 3;
}

static u16 GetNextPosition(u8 direction, u16 position, u16 min, u16 max)
{
    switch (direction)
    {
    case 1:
        if (position > min)
            position--;
        break;
    case 0:
        if (position < max)
            position++;
        break;
    case 3:
        if (position > min)
            position--;
        else
            position = max;
        break;
    case 2:
        if (position < max)
            position++;
        else
            position = min;
        break;
    }
    return position;
}

static void _SpriteCB_Dummy(struct Sprite *sprite)
{
}

static void SetSpriteTemplateForPokemonPic(u16 paletteTag, u8 imagesSet)
{
    gCreatingSpriteTemplate = sMonOrTrainerPicSpriteTemplate;
    gCreatingSpriteTemplate.paletteTag = paletteTag;
    gCreatingSpriteTemplate.images = sSpriteFrameImages_MonOrTrainerPic[imagesSet];
    gCreatingSpriteTemplate.anims = gSpriteAnimTable_81E7C64;
}

static void SetSpriteTemplateForSizeComparisonTrainerPic(u16 paletteTag, u8 imagesSet)
{
    gCreatingSpriteTemplate = sMonOrTrainerPicSpriteTemplate;
    gCreatingSpriteTemplate.paletteTag = paletteTag;
    gCreatingSpriteTemplate.images = sSpriteFrameImages_MonOrTrainerPic[imagesSet];
    gCreatingSpriteTemplate.anims = gUnknown_081EC2A4[0];
}

u16 CreateMonSpriteFromNationalDexNumber(u16 num, s16 x, s16 y, u16 paletteNum)
{
    u8 spriteId;

    num = NationalPokedexNumToSpecies(num);
    switch (num)
    {
    default:
        DecompressPicFromTable_2(
          &gMonFrontPicTable[num],
          gMonFrontPicCoords[num].coords,
          gMonFrontPicCoords[num].y_offset,
          (void *)EWRAM,
          sMonOrTrainerPicDecompressDestPtrs[paletteNum],
          num);
        break;
    case SPECIES_SPINDA:
        LoadSpecialPokePic(
          &gMonFrontPicTable[num],
          gMonFrontPicCoords[num].coords,
          gMonFrontPicCoords[num].y_offset,
          (void *)EWRAM,
          sMonOrTrainerPicDecompressDestPtrs[paletteNum],
          num,
          gSaveBlock2.pokedex.spindaPersonality,
          1);
        break;
    case SPECIES_UNOWN:
        LoadSpecialPokePic(
          &gMonFrontPicTable[num],
          gMonFrontPicCoords[num].coords,
          gMonFrontPicCoords[num].y_offset,
          (void *)EWRAM,
          sMonOrTrainerPicDecompressDestPtrs[paletteNum],
          num,
          gSaveBlock2.pokedex.unownPersonality,
          1);
        break;
    }
    LoadCompressedPalette(gMonPaletteTable[num].data, 0x100 + paletteNum * 16, 32);
    SetSpriteTemplateForPokemonPic(paletteNum, paletteNum);
    spriteId = CreateSprite(&gCreatingSpriteTemplate, x, y, 0);
    gSprites[spriteId].oam.paletteNum = paletteNum;
    return spriteId;
}

u16 CreateSizeScreenTrainerPic(u16 gender, s16 x, s16 y, u16 paletteNum)
{
    u8 spriteId;

    DecompressPicFromTable_2(
      &gTrainerFrontPicTable[gender],
      gTrainerFrontPicCoords[gender].coords,
      gTrainerFrontPicCoords[gender].y_offset,
      (void *)EWRAM,
      sMonOrTrainerPicDecompressDestPtrs[0],
      gender);
    SetSpriteTemplateForSizeComparisonTrainerPic(gender, 0);
    spriteId = CreateSprite(&gCreatingSpriteTemplate, x, y, 0);
    gSprites[spriteId].oam.paletteNum = paletteNum;
    return spriteId;
}

int DoPokedexSearch(u8 dexMode, u8 order, u8 abcGroup, u8 bodyColor, u8 type1, u8 type2)
{
    u16 species;
    u16 i;
    u16 resultsCount;
    u8 types[2];

    SortPokedex(dexMode, order);

    for (i = 0, resultsCount = 0; i < NATIONAL_DEX_COUNT; i++)
    {
        if (gPokedexView->pokedexList[i].seen)
        {
            gPokedexView->pokedexList[resultsCount] = gPokedexView->pokedexList[i];
            resultsCount++;
        }
    }
    gPokedexView->pokemonListCount = resultsCount;

    // Search by name
    if (abcGroup != 0xFF)
    {
        for (i = 0, resultsCount = 0; i < gPokedexView->pokemonListCount; i++)
        {
            u8 r3;

            species = NationalPokedexNumToSpecies(gPokedexView->pokedexList[i].dexNum);
            r3 = gSpeciesNames[species][0];
            if ((r3 >= sLetterSearchRanges[abcGroup][0] && r3 < sLetterSearchRanges[abcGroup][0] + sLetterSearchRanges[abcGroup][1])
             || (r3 >= sLetterSearchRanges[abcGroup][2] && r3 < sLetterSearchRanges[abcGroup][2] + sLetterSearchRanges[abcGroup][3]))
            {
                gPokedexView->pokedexList[resultsCount] = gPokedexView->pokedexList[i];
                resultsCount++;
            }
        }
        gPokedexView->pokemonListCount = resultsCount;
    }

    // Search by body color
    if (bodyColor != 0xFF)
    {
        for (i = 0, resultsCount = 0; i < gPokedexView->pokemonListCount; i++)
        {
            species = NationalPokedexNumToSpecies(gPokedexView->pokedexList[i].dexNum);

            if (bodyColor == gBaseStats[species].bodyColor)
            {
                gPokedexView->pokedexList[resultsCount] = gPokedexView->pokedexList[i];
                resultsCount++;
            }
        }
        gPokedexView->pokemonListCount = resultsCount;
    }

    // Search by type
    if (type1 != 0xFF || type2 != 0xFF)
    {
        if (type1 == 0xFF)
        {
            type1 = type2;
            type2 = 0xFF;
        }

        if (type2 == 0xFF)
        {
            for (i = 0, resultsCount = 0; i < gPokedexView->pokemonListCount; i++)
            {
                if (gPokedexView->pokedexList[i].owned)
                {
                    species = NationalPokedexNumToSpecies(gPokedexView->pokedexList[i].dexNum);

                    types[0] = gBaseStats[species].type1;
                    types[1] = gBaseStats[species].type2;
                    if (types[0] == type1 || types[1] == type1)
                    {
                        gPokedexView->pokedexList[resultsCount] = gPokedexView->pokedexList[i];
                        resultsCount++;
                    }
                }
            }
        }
        else
        {
            for (i = 0, resultsCount = 0; i < gPokedexView->pokemonListCount; i++)
            {
                if (gPokedexView->pokedexList[i].owned)
                {
                    species = NationalPokedexNumToSpecies(gPokedexView->pokedexList[i].dexNum);

                    types[0] = gBaseStats[species].type1;
                    types[1] = gBaseStats[species].type2;
                    if ((types[0] == type1 && types[1] == type2) || (types[0] == type2 && types[1] == type1))
                    {
                        gPokedexView->pokedexList[resultsCount] = gPokedexView->pokedexList[i];
                        resultsCount++;
                    }
                }
            }
        }
        gPokedexView->pokemonListCount = resultsCount;
    }

    if (gPokedexView->pokemonListCount != 0)
    {
        for (i = gPokedexView->pokemonListCount; i < NATIONAL_DEX_COUNT; i++)
        {
            gPokedexView->pokedexList[i].dexNum = 0xFFFF;
            gPokedexView->pokedexList[i].seen = FALSE;
            gPokedexView->pokedexList[i].owned = FALSE;

        }
    }

    return resultsCount;
}

#if ENGLISH
#define SUB_8091E20_WIDTH (208)
#elif GERMAN
#define SUB_8091E20_WIDTH (216)
#endif

void EraseAndPrintSearchTextBox(const u8 *str)
{
    sub_8072AB0(DexLearnerText(str), 9, 120, SUB_8091E20_WIDTH, 32, 1);
}

u8 LoadSearchMenu(void)
{
    return CreateTask(Task_LoadSearchMenu, 0);
}

static void Task_LoadSearchMenu(u8 taskId)
{
    u16 i;

    switch (gMain.state)
    {
    default:
    case 0:
        if (!gPaletteFade.active)
        {
            gPokedexView->currentPage = 2;
            ResetOtherVideoRegisters(0);
            LZ77UnCompVram(gPokedexMenuSearch_Gfx, (void *)VRAM);
#if LEARNER_DEMO
            if (Learner_GetLanguage())
                CpuCopy16(Learner_GetLanguage() == 1 ? gLearnerDexSearchTilesRu : gLearnerDexSearchTilesDe, (void *)VRAM, 0x1000);
#endif
            LZ77UnCompVram(gPokedexMenuSearch_Tilemap, (void *)(VRAM + 0x7800));
            LoadPalette(gPokedexMenuSearch_Pal + 1, 1, 0x7E);
            if (!IsNationalPokedexEnabled())
            {
                for (i = 0; i < 17; i++)
                {
                    ((u16 *)(VRAM + 0x7A80))[i] = ((u16 *)(VRAM + 0x7B00))[i];
                    ((u16 *)(VRAM + 0x7AC0))[i] = ((u16 *)(VRAM + 0x7B40))[i];
                    ((u16 *)(VRAM + 0x7B00))[i] = 1;
                    ((u16 *)(VRAM + 0x7B40))[i] = 1;
                }
            }
            gMain.state = 1;
        }
        break;
    case 1:
        Text_LoadWindowTemplate(&gWindowTemplate_81E7064);
        InitMenuWindow(&gWindowTemplate_81E7064);
#if LEARNER_DEMO
        LoadLearnerDexSprites();
#else
        LoadCompressedObjectPic(&sInterfaceSpriteSheet[0]);
#endif
        LoadSpritePalettes(sInterfaceSpritePalette);
        CreateSearchParameterScrollArrows(taskId);
        for (i = 0; i < 16; i++)
            gTasks[taskId].data[i] = 0;
        SetDefaultSearchModeAndOrder(taskId);
        HighlightSelectedSearchTopBarItem(0);
        PrintSelectedSearchParameters(taskId);
        gMain.state++;
        break;
    case 2:
        BeginNormalPaletteFade(0xFFFFFFFF, 0, 16, 0, RGB(0, 0, 0));
        gMain.state++;
        break;
    case 3:
        REG_BG3CNT = 0x0F03;
        REG_DISPCNT = 0x1C40;
        gMain.state++;
        break;
    case 4:
        if (!gPaletteFade.active)
        {
            gTasks[taskId].func = Task_SwitchToSearchMenuTopBar;
            gMain.state = 0;
        }
        break;
    }
}

static void Task_SwitchToSearchMenuTopBar(u8 taskId)
{
    HighlightSelectedSearchTopBarItem(gTasks[taskId].data[0]);
    PrintSelectedSearchParameters(taskId);
    gTasks[taskId].func = Task_HandleSearchTopBarInput;
}

static void Task_HandleSearchTopBarInput(u8 taskId)
{
    if (JOY_NEW(B_BUTTON))
    {
        PlaySE(SE_PC_OFF);
        gTasks[taskId].func = Task_ExitSearch;
        return;
    }
    if (JOY_NEW(A_BUTTON))
    {
        switch (gTasks[taskId].data[0])
        {
        case 0:
            PlaySE(SE_PIN);
            gTasks[taskId].data[1] = 0;
            gTasks[taskId].func = Task_SwitchToSearchMenu;
            break;
        case 1:
            PlaySE(SE_PIN);
            gTasks[taskId].data[1] = 4;
            gTasks[taskId].func = Task_SwitchToSearchMenu;
            break;
        case 2:
            PlaySE(SE_PC_OFF);
            gTasks[taskId].func = Task_ExitSearch;
            break;
        }
        return;
    }
    if (JOY_NEW(DPAD_LEFT) && gTasks[taskId].data[0] > 0)
    {
        PlaySE(SE_DEX_PAGE);
        gTasks[taskId].data[0]--;
        HighlightSelectedSearchTopBarItem(gTasks[taskId].data[0]);
    }
    if (JOY_NEW(DPAD_RIGHT) && gTasks[taskId].data[0] < 2)
    {
        PlaySE(SE_DEX_PAGE);
        gTasks[taskId].data[0]++;
        HighlightSelectedSearchTopBarItem(gTasks[taskId].data[0]);
    }
}

static void Task_SwitchToSearchMenu(u8 taskId)
{
    HighlightSelectedSearchMenuItem(gTasks[taskId].data[0], gTasks[taskId].data[1]);
    PrintSelectedSearchParameters(taskId);
    gTasks[taskId].func = Task_HandleSearchMenuInput;
}

static void Task_HandleSearchMenuInput(u8 taskId)
{
    const u8 (*r6)[4];

    if (gTasks[taskId].data[0] != 0)
    {
        if (!IsNationalPokedexEnabled())
            r6 = sSearchMovementMap_ShiftHoennDex;
        else
            r6 = sSearchMovementMap_ShiftNatDex;
    }
    else
    {
        if (!IsNationalPokedexEnabled())
            r6 = sSearchMovementMap_SearchHoennDex;
        else
            r6 = sSearchMovementMap_SearchNatDex;
    }

    if (JOY_NEW(B_BUTTON))
    {
        PlaySE(SE_BALL);
        SetDefaultSearchModeAndOrder(taskId);
        gTasks[taskId].func = Task_SwitchToSearchMenuTopBar;
        return;
    }
    if (JOY_NEW(A_BUTTON))
    {
        if (gTasks[taskId].data[1] == 6)
        {
            if (gTasks[taskId].data[0] != 0)
            {
                sPokeBallRotation = 0x40;
                gPokedexView->pokeBallRotationBackup = 0x40;
                sLastSelectedPokemon = 0;
                gPokedexView->selectedPokemonBackup = 0;
                gSaveBlock2.pokedex.mode = GetSearchModeSelection(taskId, 5);
                if (!IsNationalPokedexEnabled())
                    gSaveBlock2.pokedex.mode = 0;
                gPokedexView->dexModeBackup = gSaveBlock2.pokedex.mode;
                gSaveBlock2.pokedex.order = GetSearchModeSelection(taskId, 4);
                gPokedexView->dexOrderBackup = gSaveBlock2.pokedex.order;
                PlaySE(SE_PC_OFF);
                gTasks[taskId].func = Task_ExitSearch;
            }
            else
            {
                EraseAndPrintSearchTextBox(gDexText_Searching);
                gTasks[taskId].func = Task_StartPokedexSearch;
                PlaySE(SE_DEX_SEARCH);
            }
        }
        else
        {
            PlaySE(SE_PIN);
            gTasks[taskId].func = Task_SelectSearchMenuItem;
        }
        return;
    }

    if (JOY_NEW(DPAD_LEFT) && r6[gTasks[taskId].data[1]][0] != 0xFF)
    {
        PlaySE(SE_SELECT);
        gTasks[taskId].data[1] = r6[gTasks[taskId].data[1]][0];
        HighlightSelectedSearchMenuItem(gTasks[taskId].data[0], gTasks[taskId].data[1]);
    }
    if (JOY_NEW(DPAD_RIGHT) && r6[gTasks[taskId].data[1]][1] != 0xFF)
    {
        PlaySE(SE_SELECT);
        gTasks[taskId].data[1] = r6[gTasks[taskId].data[1]][1];
        HighlightSelectedSearchMenuItem(gTasks[taskId].data[0], gTasks[taskId].data[1]);
    }
    if (JOY_NEW(DPAD_UP) && r6[gTasks[taskId].data[1]][2] != 0xFF)
    {
        PlaySE(SE_SELECT);
        gTasks[taskId].data[1] = r6[gTasks[taskId].data[1]][2];
        HighlightSelectedSearchMenuItem(gTasks[taskId].data[0], gTasks[taskId].data[1]);
    }
    if (JOY_NEW(DPAD_DOWN) && r6[gTasks[taskId].data[1]][3] != 0xFF)
    {
        PlaySE(SE_SELECT);
        gTasks[taskId].data[1] = r6[gTasks[taskId].data[1]][3];
        HighlightSelectedSearchMenuItem(gTasks[taskId].data[0], gTasks[taskId].data[1]);
    }
}

static void Task_StartPokedexSearch(u8 taskId)
{
    u8 r10 = GetSearchModeSelection(taskId, 5);
    u8 r9 = GetSearchModeSelection(taskId, 4);
    u8 r8 = GetSearchModeSelection(taskId, 0);
    u8 r6 = GetSearchModeSelection(taskId, 1);
    u8 r4 = GetSearchModeSelection(taskId, 2);
    u8 r0 = GetSearchModeSelection(taskId, 3);

    DoPokedexSearch(r10, r9, r8, r6, r4, r0);
    gTasks[taskId].func = Task_WaitAndCompleteSearch;
}

static void Task_WaitAndCompleteSearch(u8 taskId)
{
    if (!IsSEPlaying())
    {
        if (gPokedexView->pokemonListCount != 0)
        {
            PlaySE(SE_SUCCESS);
            EraseAndPrintSearchTextBox(gDexText_SearchComplete);
        }
        else
        {
            PlaySE(SE_FAILURE);
            EraseAndPrintSearchTextBox(gDexText_NoMatching);
        }
        gTasks[taskId].func = Task_SearchCompleteWaitForInput;
    }
}

static void Task_SearchCompleteWaitForInput(u8 taskId)
{
    if (JOY_NEW(A_BUTTON))
    {
        if (gPokedexView->pokemonListCount != 0)
        {
            gPokedexView->screenSwitchState = 1;
            gPokedexView->dexMode = GetSearchModeSelection(taskId, 5);
            gPokedexView->dexOrder = GetSearchModeSelection(taskId, 4);
            gTasks[taskId].func = Task_ExitSearch;
            PlaySE(SE_PC_OFF);
        }
        else
        {
            gTasks[taskId].func = Task_SwitchToSearchMenu;
            PlaySE(SE_BALL);
        }
    }
}

static void PrintSelectorArrow(u16 a, int unused)
{
    MenuCursor_SetPos814AD7C(0x90, (a * 2 + 1) * 8);
}

static void Task_SelectSearchMenuItem(u8 taskId)
{
    u8 r0;
    u16 *p1;
    u16 *p2;

    DrawOrEraseSearchParameterBox(0);
    r0 = gTasks[taskId].data[1];
    p1 = (u16 *)&gTasks[taskId].data[sSearchOptions[r0].taskDataCursorPos];
    p2 = (u16 *)&gTasks[taskId].data[sSearchOptions[r0].taskDataScrollOffset];
    gTasks[taskId].data[14] = *p1;
    gTasks[taskId].data[15] = *p2;
    PrintSearchParameterText(taskId);
    CreateBlendedOutlineCursor(16, 0xFFFF, 12, 0x2D9F, 11);
    PrintSelectorArrow(*p1, 1);
    gTasks[taskId].func = Task_HandleSearchParameterInput;
}

static void Task_HandleSearchParameterInput(u8 taskId)
{
    u8 r1;
    const struct SearchOptionText *r8;
    u16 *p1;
    u16 *p2;
    u16 r2;
    bool8 r3;

    r1 = gTasks[taskId].data[1];
    r8 = sSearchOptions[r1].texts;
    p1 = (u16 *)&gTasks[taskId].data[sSearchOptions[r1].taskDataCursorPos];
    p2 = (u16 *)&gTasks[taskId].data[sSearchOptions[r1].taskDataScrollOffset];
    r2 = sSearchOptions[r1].numOptions - 1;
    if (JOY_NEW(A_BUTTON))
    {
        sub_814ADC8();
        PlaySE(SE_PIN);
        Menu_EraseWindowRect(18, 1, 28, 12);
        DrawOrEraseSearchParameterBox(1);
        gTasks[taskId].func = Task_SwitchToSearchMenu;
        return;
    }
    if (JOY_NEW(B_BUTTON))
    {
        sub_814ADC8();
        PlaySE(SE_BALL);
        Menu_EraseWindowRect(18, 1, 28, 12);
        DrawOrEraseSearchParameterBox(1);
        *p1 = gTasks[taskId].data[14];
        *p2 = gTasks[taskId].data[15];
        gTasks[taskId].func = Task_SwitchToSearchMenu;
        return;
    }
    r3 = FALSE;
    if (JOY_REPT(DPAD_UP))
    {
        if (*p1 != 0)
        {
            PrintSelectorArrow(*p1, 0);
            (*p1)--;
            PrintSelectorArrow(*p1, 1);
            r3 = TRUE;
        }
        else if (*p2 != 0)
        {
            (*p2)--;
            PrintSearchParameterText(taskId);
            PrintSelectorArrow(*p1, 1);
            r3 = TRUE;
        }
        if (r3)
        {
            PlaySE(SE_SELECT);
            EraseAndPrintSearchTextBox(r8[*p1 + *p2].description);
        }
        return;
    }
    if (JOY_REPT(DPAD_DOWN))
    {
        if (*p1 < 5 && *p1 < r2)
        {
            PrintSelectorArrow(*p1, 0);
            (*p1)++;
            PrintSelectorArrow(*p1, 1);
            r3 = TRUE;
        }
        else if (r2 > 5 && *p2 < r2 - 5)
        {
            (*p2)++;
            PrintSearchParameterText(taskId);
            PrintSelectorArrow(5, 1);
            r3 = TRUE;
        }
        if (r3)
        {
            PlaySE(SE_SELECT);
            EraseAndPrintSearchTextBox(r8[*p1 + *p2].description);
        }
        return;
    }
}

static void Task_ExitSearch(u8 taskId)
{
    BeginNormalPaletteFade(0xFFFFFFFF, 0, 0, 16, RGB(0, 0, 0));
    gTasks[taskId].func = Task_ExitSearchWaitForFade;
}

static void Task_ExitSearchWaitForFade(u8 taskId)
{
    if (!gPaletteFade.active)
        DestroyTask(taskId);
}

#define VRAM_ADDR(a, b, c) *(u16 *)(BG_VRAM + (15 * 0x800) + (c) * 64 + ((b) + (a))*2)
void SetSearchRectHighlight(u8 a, u8 b, u8 c, u8 d)
{
    u16 i, j;

    for (i = 0; i < d; i++)
    {
        j = VRAM_ADDR(i, b, c);
        j &= 0xFFF;
        j |= a << 12;

        VRAM_ADDR(i, b, c) = j;

        j = VRAM_ADDR(i, b, c + 1);
        j &= 0xFFF;
        j |= a << 12;
        VRAM_ADDR(i, b, c + 1) = j;
    }
}

static void DrawSearchMenuItemBgHighlight(u8 searchBg, u8 unselected, u8 disabled)
{
    u8 r5 = (unselected & 1) | ((disabled & 1) << 1);

    switch (searchBg)
    {
    case 0:
    case 1:
    case 2:
        SetSearchRectHighlight(r5,
            sSearchMenuTopBarItems[searchBg].highlightX,
            sSearchMenuTopBarItems[searchBg].highlightY,
            sSearchMenuTopBarItems[searchBg].highlightWidth);
        break;
    case 3:
    case 4:
    case 7:
    case 8:
        SetSearchRectHighlight(r5,
            sSearchMenuItems[searchBg - 3].titleBgX,
            sSearchMenuItems[searchBg - 3].titleBgY,
            sSearchMenuItems[searchBg - 3].titleBgWidth);
        // fall through
    case 5:
    case 6:
        SetSearchRectHighlight(r5,
            sSearchMenuItems[searchBg - 3].selectionBgX,
            sSearchMenuItems[searchBg - 3].selectionBgY,
            sSearchMenuItems[searchBg - 3].selectionBgWidth);
        break;
    case 10:
        SetSearchRectHighlight(
            r5, sSearchMenuItems[2].titleBgX, sSearchMenuItems[2].titleBgY, sSearchMenuItems[2].titleBgWidth);
        break;
    case 9:
        if (!IsNationalPokedexEnabled())
            SetSearchRectHighlight(r5,
                sSearchMenuItems[searchBg - 3].titleBgX,
                sSearchMenuItems[searchBg - 3].titleBgY - 2,
                sSearchMenuItems[searchBg - 3].titleBgWidth);
        else
            SetSearchRectHighlight(r5,
                sSearchMenuItems[searchBg - 3].titleBgX,
                sSearchMenuItems[searchBg - 3].titleBgY,
                sSearchMenuItems[searchBg - 3].titleBgWidth);
        break;
    }
}

static void SetInitialSearchMenuBgHighlights(u8 topBarItem)
{
    switch (topBarItem)
    {
    case 0:
        DrawSearchMenuItemBgHighlight(0, 0, 0);
        DrawSearchMenuItemBgHighlight(1, 1, 0);
        DrawSearchMenuItemBgHighlight(2, 1, 0);
        DrawSearchMenuItemBgHighlight(3, 1, 0);
        DrawSearchMenuItemBgHighlight(4, 1, 0);
        DrawSearchMenuItemBgHighlight(10, 1, 0);
        DrawSearchMenuItemBgHighlight(5, 1, 0);
        DrawSearchMenuItemBgHighlight(6, 1, 0);
        DrawSearchMenuItemBgHighlight(7, 1, 0);
        DrawSearchMenuItemBgHighlight(8, 1, 0);
        DrawSearchMenuItemBgHighlight(9, 1, 0);
        break;
    case 1:
        DrawSearchMenuItemBgHighlight(0, 1, 0);
        DrawSearchMenuItemBgHighlight(1, 0, 0);
        DrawSearchMenuItemBgHighlight(2, 1, 0);
        DrawSearchMenuItemBgHighlight(3, 1, 1);
        DrawSearchMenuItemBgHighlight(4, 1, 1);
        DrawSearchMenuItemBgHighlight(10, 1, 1);
        DrawSearchMenuItemBgHighlight(5, 1, 1);
        DrawSearchMenuItemBgHighlight(6, 1, 1);
        DrawSearchMenuItemBgHighlight(7, 1, 0);
        DrawSearchMenuItemBgHighlight(8, 1, 0);
        DrawSearchMenuItemBgHighlight(9, 1, 0);
        break;
    case 2:
        DrawSearchMenuItemBgHighlight(0, 1, 0);
        DrawSearchMenuItemBgHighlight(1, 1, 0);
        DrawSearchMenuItemBgHighlight(2, 0, 0);
        DrawSearchMenuItemBgHighlight(3, 1, 1);
        DrawSearchMenuItemBgHighlight(4, 1, 1);
        DrawSearchMenuItemBgHighlight(10, 1, 1);
        DrawSearchMenuItemBgHighlight(5, 1, 1);
        DrawSearchMenuItemBgHighlight(6, 1, 1);
        DrawSearchMenuItemBgHighlight(7, 1, 1);
        DrawSearchMenuItemBgHighlight(8, 1, 1);
        DrawSearchMenuItemBgHighlight(9, 1, 1);
        break;
    }
}

static void HighlightSelectedSearchTopBarItem(u8 topBarItem)
{
    SetInitialSearchMenuBgHighlights(topBarItem);
    EraseAndPrintSearchTextBox(sSearchMenuTopBarItems[topBarItem].text);
}

static void HighlightSelectedSearchMenuItem(u8 topBarItem, u8 menuItem)
{
    SetInitialSearchMenuBgHighlights(topBarItem);
    switch (menuItem)
    {
    case 0:
        DrawSearchMenuItemBgHighlight(3, 0, 0);
        break;
    case 1:
        DrawSearchMenuItemBgHighlight(4, 0, 0);
        break;
    case 2:
        DrawSearchMenuItemBgHighlight(10, 0, 0);
        DrawSearchMenuItemBgHighlight(5, 0, 0);
        break;
    case 3:
        DrawSearchMenuItemBgHighlight(10, 0, 0);
        DrawSearchMenuItemBgHighlight(6, 0, 0);
        break;
    case 4:
        DrawSearchMenuItemBgHighlight(7, 0, 0);
        break;
    case 5:
        DrawSearchMenuItemBgHighlight(8, 0, 0);
        break;
    case 6:
        DrawSearchMenuItemBgHighlight(9, 0, 0);
        break;
    }
    EraseAndPrintSearchTextBox(sSearchMenuItems[menuItem].text);
}

static void PrintSelectedSearchParameters(u8 taskId)
{
    u16 var;

    var = gTasks[taskId].data[6] + gTasks[taskId].data[7];
    StringCopy(gStringVar1, DexLearnerText(sDexSearchNameOptions[var].title));
    Menu_PrintTextPixelCoords(gUnknown_083B5AB2, 45, 16, 1);

    var = gTasks[taskId].data[8] + gTasks[taskId].data[9];
    StringCopy(gStringVar1, DexLearnerText(sDexSearchColorOptions[var].title));
    Menu_PrintTextPixelCoords(gUnknown_083B5AB2, 45, 32, 1);

    var = gTasks[taskId].data[10] + gTasks[taskId].data[11];
    StringCopy(gStringVar1, DexLearnerText(sDexSearchTypeOptions[var].title));
    Menu_PrintTextPixelCoords(gUnknown_083B5AAC, 45, 48, 1);

    var = gTasks[taskId].data[12] + gTasks[taskId].data[13];
    StringCopy(gStringVar1, DexLearnerText(sDexSearchTypeOptions[var].title));
    Menu_PrintTextPixelCoords(gUnknown_083B5AAC, 93, 48, 1);

    var = gTasks[taskId].data[4] + gTasks[taskId].data[5];
    StringCopy(gStringVar1, DexLearnerText(sDexOrderOptions[var].title));
    Menu_PrintTextPixelCoords(gUnknown_083B5AB2, 45, 64, 1);

    if (IsNationalPokedexEnabled())
    {
        var = gTasks[taskId].data[2] + gTasks[taskId].data[3];
        StringCopy(gStringVar1, DexLearnerText(sDexModeOptions[var].title));
        Menu_PrintTextPixelCoords(gUnknown_083B5AB2, 45, 80, 1);
    }
}

static void DrawOrEraseSearchParameterBox(u8 a)
{
    u16 i;
    u16 j;

    if (a == 0)
    {
        *((u16 *)(VRAM + 0x7800 + 0x22)) = 0xC0B;
        for (i = 0x12; i < 0x1D; i++)
            *((u16 *)(VRAM + 0x7800 + i * 2)) = 0x80D;
        *((u16 *)(VRAM + 0x7800 + 0x3A)) = 0x80B;
        for (j = 1; j < 13; j++)
        {
            *((u16 *)(VRAM + 0x7800 + 0x22 + j * 64)) = 0x40A;
            for (i = 0x12; i < 0x1D; i++)
                *((u16 *)(VRAM + 0x7800 + j * 64 + i * 2)) = 2;
            *((u16 *)(VRAM + 0x7800 + 0x3A + j * 64)) = 0xA;
        }
        *((u16 *)(VRAM + 0x7800 + 0x362)) = 0x40B;
        for (i = 0x12; i < 0x1D; i++)
            *((u16 *)(VRAM + 0x7800 + 0x340 + i * 2)) = 0xD;
        *((u16 *)(VRAM + 0x7800 + 0x37A)) = 0xB;
    }
    else
    {
        for (j = 0; j < 14; j++)
        {
            for (i = 0x11; i < 0x1E; i++)
            {
                *((u16 *)(VRAM + 0x7800 + j * 64 + i * 2)) = 0x4F;
            }
        }
    }
}

// Prints the currently viewable search parameter titles in the right-hand text box
// and the currently selected search parameter description in the bottom text box
static void PrintSearchParameterText(u8 taskId)
{
    const struct SearchOptionText *r6 = sSearchOptions[gTasks[taskId].data[1]].texts;
    const u16 *r8 = &gTasks[taskId].data[sSearchOptions[gTasks[taskId].data[1]].taskDataCursorPos];
    const u16 *r7 = &gTasks[taskId].data[sSearchOptions[gTasks[taskId].data[1]].taskDataScrollOffset];
    u16 i;
    u16 j;

    Menu_EraseWindowRect(18, 1, 28, 12);
    for (i = 0, j = *r7; i < 6; i++, j++)
    {
        if (r6[j].title == NULL)
            break;
        Menu_PrintText(DexLearnerText(r6[j].title), 18, i * 2 + 1);
    }
    EraseAndPrintSearchTextBox(r6[*r8 + *r7].description);
}

static u8 GetSearchModeSelection(u8 taskId, u8 b)
{
    const u16 *ptr1 = &gTasks[taskId].data[sSearchOptions[b].taskDataCursorPos];
    const u16 *ptr2 = &gTasks[taskId].data[sSearchOptions[b].taskDataScrollOffset];
    u16 r2 = *ptr1 + *ptr2;

    switch (b)
    {
    default:
        return 0;
    case 5:
        return sPokedexModes[r2];
    case 4:
        return sOrderOptions[r2];
    case 0:
        if (r2 == 0)
            return 0xFF;
        else
            return r2;
    case 1:
        if (r2 == 0)
            return 0xFF;
        else
            return r2 - 1;
    case 2:
    case 3:
        return sDexSearchTypeIds[r2];
    }
}

static void SetDefaultSearchModeAndOrder(u8 taskId)
{
    u16 r3;

    switch (gPokedexView->dexModeBackup)
    {
    default:
    case 0:
        r3 = 0;
        break;
    case 1:
        r3 = 1;
        break;
    }
    gTasks[taskId].data[2] = r3;

    switch (gPokedexView->dexOrderBackup)
    {
    default:
    case 0:
        r3 = 0;
        break;
    case 1:
        r3 = 1;
        break;
    case 2:
        r3 = 2;
        break;
    case 3:
        r3 = 3;
        break;
    case 4:
        r3 = 4;
        break;
    case 5:
        r3 = 5;
        break;
    }
    gTasks[taskId].data[4] = r3;
}

static bool8 SearchParamCantScrollUp(u8 taskId)
{
    u8 val1 = gTasks[taskId].data[1];
    const u16 *ptr = (const u16 *)&gTasks[taskId].data[sSearchOptions[val1].taskDataScrollOffset];
    u16 val2 = sSearchOptions[val1].numOptions - 1;

    if (val2 > 5 && *ptr != 0)
        return FALSE;
    else
        return TRUE;
}

static bool8 SearchParamCantScrollDown(u8 taskId)
{
    u8 val1 = gTasks[taskId].data[1];
    const u16 *ptr = (const u16 *)&gTasks[taskId].data[sSearchOptions[val1].taskDataScrollOffset];
    u16 val2 = sSearchOptions[val1].numOptions - 1;

    if (val2 > 5 && *ptr < val2 - 5)
        return FALSE;
    else
        return TRUE;
}

static void SpriteCB_SearchParameterScrollArrow(struct Sprite *sprite)
{
    if (gTasks[sprite->data[0]].func == Task_HandleSearchParameterInput)
    {
        u8 val;

        if (sprite->data[1] != 0)
        {
            if (SearchParamCantScrollDown(sprite->data[0]))
                sprite->invisible = TRUE;
            else
                sprite->invisible = FALSE;
        }
        else
        {
            if (SearchParamCantScrollUp(sprite->data[0]))
                sprite->invisible = TRUE;
            else
                sprite->invisible = FALSE;
        }
        val = sprite->data[2] + sprite->data[1] * 128;
        sprite->y2 = gSineTable[val] / 128;
        sprite->data[2] += 8;
    }
    else
    {
        sprite->invisible = TRUE;
    }
}

static void CreateSearchParameterScrollArrows(u8 taskId)
{
    u8 spriteId;

    spriteId = CreateSprite(&sScrollArrowSpriteTemplate, 184, 4, 0);
    gSprites[spriteId].data[0] = taskId;
    gSprites[spriteId].data[1] = 0;
    gSprites[spriteId].callback = SpriteCB_SearchParameterScrollArrow;

    spriteId = CreateSprite(&sScrollArrowSpriteTemplate, 184, 108, 0);
    gSprites[spriteId].data[0] = taskId;
    gSprites[spriteId].data[1] = 1;
    gSprites[spriteId].vFlip = TRUE;
    gSprites[spriteId].callback = SpriteCB_SearchParameterScrollArrow;
}
