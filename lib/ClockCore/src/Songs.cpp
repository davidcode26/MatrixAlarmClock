// Songs.cpp -- melodies for the themed alarm (notation in Songs.h).
#include "Songs.h"

namespace cc {

namespace {

// ---------------------------------------------------------------- Christmas
const Song kJingleBells = {"Jingle Bells", false, 16, false, 0, 116,
  "E E E8 | E E E8 | E G C6 D2 | E16 | F F F6 F2 | F E E E2 E2 | E D D E | D8 G8 | "
  "E E E8 | E E E8 | E G C6 D2 | E16 | F F F F | F E E E2 E2 | G G F D | C16"};
const Song kDeckTheHalls = {"Deck the Halls", false, 16, false, 0, 112,
  "G6 F2 E D | C D E C | D2 E2 F2 D2 E6 D2 | C B, C8 | G6 F2 E D | C D E C | D2 E2 F2 D2 E6 D2 | C B, C8 | "
  "D6 E2 F D | E6 F2 G D | E2 F2 G A2 B2 c | B A G8 | G6 F2 E D | C D E C | A2 A2 A2 A2 G6 F2 | E D C8"};
const Song kWeWish = {"We Wish You a Merry Christmas", false, 12, false, 4, 132,
  "G | c c2 d2 c2 B2 | A A A | d d2 e2 d2 c2 | B G G | e e2 f2 e2 d2 | c A G2 G2 | A d B | c8"};
const Song kSilentNight = {"Silent Night", false, 12, true, 0, 46,
  "G3 A1 G2 E6 | G3 A1 G2 E6 | d4 d2 B6 | c4 c2 G6 | A4 A2 c3 B1 A2 | G3 A1 G2 E6 | "
  "A4 A2 c3 B1 A2 | G3 A1 G2 E6 | d4 d2 f3 d1 B2 | c6 e6 | c2 G2 E2 G3 F1 D2 | C12"};
const Song kWenceslas = {"Good King Wenceslas", false, 16, false, 0, 104,
  "C C C D | C C G,8 | A, G, A, B, | C8 C8 | C C C D | C C G,8 | A, G, A, B, | C8 C8 | "
  "G F E D | E D C8 | A, G, A, B, | C8 C8 | G, G, A, B, | C D E8 | G F E D | C8 F8 | C16"};

// ---------------------------------------------------------------- the rest of the year
const Song kAuldLangSyne = {"Auld Lang Syne", false, 16, false, 4, 84,
  "G, | C6 C2 C E | D6 C2 D E | C6 C2 E G | A12 A | G6 E2 E C | D6 C2 D E | C6 A,2 A, G, | C12"};
const Song kGreensleeves = {"Greensleeves", true, 12, true, 2, 50,
  "A2 | c4 d2 e3 f1 e2 | d4 B2 G3 A1 B2 | c4 A2 A3 ^G1 A2 | B4 ^G2 E4 A2 | "
  "c4 d2 e3 f1 e2 | d4 B2 G3 A1 B2 | c3 B1 A2 ^G3 ^F1 ^G2 | A6 A4"};
const Song kFurElise = {"Fur Elise (Beethoven)", true, 6, true, 2, 60,
  "e1 ^d1 | e1 ^d1 e1 B1 d1 c1 | A2 z1 C1 E1 A1 | B2 z1 E1 ^G1 B1 | c2 z1 E1 e1 ^d1 | "
  "e1 ^d1 e1 B1 d1 c1 | A2 z1 C1 E1 A1 | B2 z1 E1 c1 B1 | A4"};
const Song kSaints = {"When the Saints Go Marching In", false, 16, false, 0, 120,
  "z C E F | G16 | z C E F | G16 | z C E F | G8 E8 | C8 E8 | D16 | "
  "z E E D | C12 C | E8 G8 | G F12 | z E F G | E8 C8 | D12 D | C16"};
const Song kWasherwoman = {"The Irish Washerwoman", false, 12, true, 4, 112,
  "g2 f2 | e2 c2 c2 G2 c2 c2 | e2 c2 e2 g2 f2 e2 | f2 d2 d2 A2 d2 d2 | f2 d2 f2 a2 g2 f2 | "
  "e2 c2 c2 G2 c2 c2 | e2 c2 e2 g2 f2 e2 | f2 e2 f2 d2 g2 f2 | e2 c2 c4"};
const Song kHotCrossBuns = {"Hot Cross Buns", false, 16, false, 0, 108,
  "E D C8 | E D C8 | C2 C2 C2 C2 D2 D2 D2 D2 | E D C8"};
const Song kSpringMorning = {"Spring Morning (original)", false, 12, true, 2, 66,
  "G2 | c4 B2 A4 G2 | A4 B2 c6 | G4 E2 F4 D2 | E10 G2 | c4 d2 e4 c2 | d4 B2 G6 | A4 F2 G4 B,2 | C10"};
const Song kCucaracha = {"La Cucaracha", false, 16, false, 6, 132,
  "G,2 G,2 G,2 | C6 E10 | z10 G,2 G,2 G,2 | C6 E10 | z C C2 B,2 B,2 A,2 | A,2 G,6 z2 G,2 G,2 G,2 | "
  "B,6 D10 | z10 G,2 G,2 G,2 | B,6 D10 | z G A2 G2 F2 E2 | D2 C8"};
const Song kHatDance = {"Jarabe Tapatio (Mexican Hat Dance)", false, 16, false, 0, 120,
  "z2 G,2 C2 z2 G,2 C2 z2 G,2 | C z2 G,2 C2 D2 E2 F2 | G E C z | z2 G,2 B,2 z2 G,2 B,2 z2 G,2 | "
  "B, z2 G,2 B,2 C2 D2 E2 | F D B, z | z2 G,2 C2 z2 G,2 C2 z2 G,2 | C z2 G,2 C2 D2 E2 F2 | G A2 G2 F D | C8 z8"};
const Song kLullaby = {"Brahms' Lullaby", false, 12, false, 4, 72,
  "E2 E2 | G8 E2 E2 | G8 E2 G2 | c B6 A2 | A G D2 E2 | F D D2 E2 | F8 D2 F2 | B2 A2 G B | c8"};
const Song kMorningMood = {"Morning Mood (Grieg)", false, 12, true, 0, 50,
  "E2 D2 C2 B,2 C2 D2 | E2 D2 C2 B,2 C2 D2 | E2 D2 E2 G2 E2 G2 | A2 E2 A2 G2 E2 D2 | C12"};
const Song kAmerica = {"America the Beautiful", false, 16, false, 4, 92,
  "G | G6 E2 E G | G6 D2 D E | F G A B | G12 G | G6 E2 E G | G6 D2 D d | ^c d e A | d12 G | "
  "e6 e2 d c | c6 B2 B c | d B A G | c12 c | c6 A2 A c | c6 G2 G G | A c G E | D F E D | C12"};
const Song kMyCountry = {"My Country, 'Tis of Thee", false, 12, false, 0, 88,
  "C C D | B,6 C2 D | E E F | E6 D2 C | D C B, | C12 | G G G | G6 F2 E | F F F | F6 E2 D | "
  "E F2 E2 D2 C2 | E6 F2 G | A2 F2 E D | C12"};
const Song kYankeeDoodle = {"Yankee Doodle", false, 16, false, 0, 120,
  "C2 C2 D2 E2 C2 E2 D2 G,2 | C2 C2 D2 E2 C B, | C2 C2 D2 E2 F2 E2 D2 C2 | B,2 G,2 A,2 B,2 C C | "
  "A,3 B,1 A,2 G,2 A,2 B,2 C | G,3 A,1 G,2 F,2 E, G, | A,3 B,1 A,2 G,2 A,2 B,2 C2 A,2 | G,2 C2 B,2 D2 C C"};
const Song kJollyGood = {"For He's a Jolly Good Fellow", false, 12, true, 2, 72,
  "C2 | E4 E2 E2 D2 E2 | F6 E4 E2 | D4 D2 D2 C2 D2 | E6 C4 C2 | E4 E2 E2 D2 E2 | F6 A4 A2 | G4 G2 F4 D2 | C10"};
const Song kBallGame = {"Take Me Out to the Ball Game", false, 12, false, 0, 160,
  "c8 A | G E G | D12 | c8 A | G E G | G12 | A ^G A | E F G | A8 F | D12 | A8 A | A B c | d B A | "
  "G E D | C8 D | E F G | A12 | A B c | c12 | c c c | c B A | G ^F G | A12 | B12 | c12"};
const Song kTwinkle = {"Twinkle, Twinkle, Little Star", false, 16, false, 0, 104,
  "C C G G | A A G8 | F F E E | D D C8 | G G F F | E E D8 | G G F F | E E D8 | "
  "C C G G | A A G8 | F F E E | D D C8"};
const Song kFrereJacques = {"Frere Jacques", false, 16, false, 0, 112,
  "C D E C | C D E C | E F G8 | E F G8 | G2 A2 G2 F2 E C | G2 A2 G2 F2 E C | C G, C8 | C G, C8"};
const Song kRowYourBoat = {"Row, Row, Row Your Boat", false, 12, true, 0, 60,
  "C6 C6 | C4 D2 E6 | E4 D2 E4 F2 | G12 | c2 c2 c2 G2 G2 G2 | E2 E2 E2 C2 C2 C2 | G4 F2 E4 D2 | C12"};
const Song kThisOldMan = {"This Old Man", false, 16, false, 0, 116,
  "G E G8 | G E G8 | A G F E | D E F8 | E2 F2 G C C2 C2 | C2 D2 E2 F2 G8 | G D D F | E D C8"};
const Song kMountainKing = {"In the Hall of the Mountain King (Grieg)", true, 16, false, 0, 100,
  "A2 B2 c2 d2 e2 c2 e4 | ^d2 B2 ^d4 =d2 _B2 d4 | A2 B2 c2 d2 e2 c2 e2 a2 | g2 e2 c2 e2 g8 | "
  "A2 B2 c2 d2 e2 c2 e4 | ^d2 B2 ^d4 =d2 _B2 d4 | A2 B2 c2 d2 e2 c2 e2 a2 | g2 e2 c2 e2 a8"};
const Song kToccata = {"Toccata in D minor (Bach)", true, 16, false, 0, 54,
  "e2 d1 e12 z1 | d1 c1 B1 A1 ^G4 A8 | E2 D1 E12 z1 | D1 C1 B,1 A,1 ^G,4 A,8 | A,16"};
const Song kDiesIrae = {"Dies Irae (plainchant)", true, 16, false, 0, 76,
  "c B c A | B G A8 | c c d c | B A B8 | c B c A | B G A8"};
const Song kMarigoldWaltz = {"Marigold Waltz (original)", true, 12, false, 4, 96,
  "E | A8 B | c8 B | A ^G A | B12 | B c d | e8 d | c B A | B12 | e8 d | c8 B | A c e | a12 | "
  "g f e | d c B | A ^G B | A8"};
const Song kCandleWaltz = {"Vals de las Velas (original)", false, 12, false, 4, 100,
  "G | c8 e | d8 c | B A G | A12 | F A c | B8 A | G F E | D12 | G c e | d8 c | B d f | e12 | "
  "d c A | G E F | D B, D | C8"};
const Song kOldHundredth = {"Old Hundredth", false, 16, false, 0, 84,
  "C8 C B, | A, G, C D | E8 E8 | E E D C | F E D8 | C8 D E | D C A, B, | C8 G8 | E C D F | E D C8"};
const Song kHarvestHome = {"Harvest Home (original)", false, 16, false, 4, 100,
  "G, | C E G E | F A G8 | E G c B | A G E8 | F A G E | D F E C | D G, B, D | C12"};
const Song kCandleDance = {"Candle Dance (original)", true, 16, false, 0, 120,
  "E2 F2 ^G2 A2 B A | ^G2 F2 E2 F2 ^G8 | A2 B2 c2 d2 e d | c2 B2 A2 ^G2 A8 | "
  "e2 d2 c2 B2 c A | d2 c2 B2 A2 B ^G | A2 B2 c2 B2 A2 ^G2 F2 E2 | ^G B A8"};
const Song kDreidelSpin = {"Dreidel Spin (original)", true, 16, false, 0, 132,
  "A2 A2 c2 A2 e e | d2 c2 B2 A2 B8 | ^G2 ^G2 B2 ^G2 d d | c2 B2 A2 ^G2 A8 | "
  "e2 e2 f2 e2 d2 d2 e2 d2 | c2 c2 d2 c2 B8 | A2 c2 B2 A2 ^G2 B2 A2 ^G2 | A E A8"};
const Song kHappyBirthday = {"Happy Birthday to You", false, 12, false, 4, 100,
  "G,3 G,1 | A, G, C | B,8 G,3 G,1 | A, G, D | C8 G,3 G,1 | G E C | B, A, F3 F1 | E C D | C8"};

const Song *const kChristmas[] = {&kJingleBells, &kDeckTheHalls, &kWeWish, &kSilentNight, &kWenceslas};
const Song *const kNewYear[] = {&kAuldLangSyne};
const Song *const kValentine[] = {&kGreensleeves, &kFurElise};
const Song *const kMardiGras[] = {&kSaints};
const Song *const kStPatrick[] = {&kWasherwoman};
const Song *const kEaster[] = {&kHotCrossBuns, &kSpringMorning};
const Song *const kFiesta[] = {&kCucaracha, &kHatDance};
const Song *const kMothers[] = {&kLullaby, &kMorningMood};
const Song *const kPatriotic[] = {&kAmerica, &kMyCountry};
const Song *const kJuly4[] = {&kYankeeDoodle, &kAmerica, &kMyCountry};
const Song *const kFathers[] = {&kJollyGood, &kBallGame};
const Song *const kSchool[] = {&kTwinkle, &kFrereJacques, &kRowYourBoat, &kThisOldMan};
const Song *const kHalloween[] = {&kMountainKing, &kToccata, &kDiesIrae};
const Song *const kMuertos[] = {&kMarigoldWaltz, &kCandleWaltz};
const Song *const kThanks[] = {&kOldHundredth, &kHarvestHome};
const Song *const kHanukkah[] = {&kCandleDance, &kDreidelSpin};
const Song *const kBirthday[] = {&kHappyBirthday};

}  // namespace

#define SONGS(a) (*list = a, (int)(sizeof(a) / sizeof(a[0])))

int songsFor(Season s, const Song *const **list) {
  switch (s) {
    case Season::NewYear: return SONGS(kNewYear);
    case Season::Valentine: return SONGS(kValentine);
    case Season::MardiGras: return SONGS(kMardiGras);
    case Season::StPatrick: return SONGS(kStPatrick);
    case Season::Easter: return SONGS(kEaster);
    case Season::Fiesta:
    case Season::CincoDeMayo: return SONGS(kFiesta);
    case Season::MothersDay: return SONGS(kMothers);
    case Season::MemorialDay:
    case Season::VeteransDay: return SONGS(kPatriotic);
    case Season::FathersDay: return SONGS(kFathers);
    case Season::July4: return SONGS(kJuly4);
    case Season::BackToSchool: return SONGS(kSchool);
    case Season::Halloween: return SONGS(kHalloween);
    case Season::DiaDeMuertos: return SONGS(kMuertos);
    case Season::Thanksgiving: return SONGS(kThanks);
    case Season::Hanukkah: return SONGS(kHanukkah);
    case Season::Christmas: return SONGS(kChristmas);
    case Season::Birthday: return SONGS(kBirthday);
    default: *list = nullptr; return 0;
  }
}

}  // namespace cc
