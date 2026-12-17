#pragma once
#include <array>
#include <string_view>

namespace johnmon {
// One hand-pixelled plate per field guide ID, facing right. Dots are transparent;
// a/b/c/d are shadow, coat, highlight and accent. k and w are ink and pearl.
struct Plate {
    int id;
    unsigned a, b, c, d;
    std::string_view pixels;
};
inline constexpr Plate plates[]{// 001 Emberfox
                                {1, 0xa63a32, 0xef6827, 0xffac38, 0xffdf66, R"(
......c.......b
.....cb......bb
.....cbb....bab
..d..bawb..cbwb
.d...bawbbbbbab
.dd..abbbccbbbbb
cddc..bbbccbbbbb
cdddc.bbkwbbbkbb
bcddb.abkkbbbkkwwk
.bccbb.abbbwwwwww
..baabbbbbwwww
...aaabbcbwww
.....abbabbb
.....aw..awb)"},
                                // 002 Flarevix
                                {2, 0x811c38, 0xd73431, 0xff7026, 0xffdd47, R"(
........b.......c
..d.....bb.....cb
...dc...babb..cab
..cdc...bcabbbcab
.dccb..cbbbbccbbbb
.cdbb.cbbbdbbbbdcb
.ccbbcbdbcwkbbbkbb
..cbabcbbcbbbbbbwwk
...baabbdcbdwwwcw
....abbbbbccwwcc
...abbbbbbcdcddc
...abbaabbcbccb
..ab..a..ab.ba
..cd..d..cd.cd)"},
                                // 003 Pyrodrake
                                {3, 0x302138, 0x50405a, 0xed5429, 0xffba32, R"(
....d.....d.......d
...dc....dc...c..dc
..dcbd..dcb..cbbcb
.dcbccd.cbba.bacabb
.cbcdccdbbbaabbcbbb
.ccddcbbaabcbabbdka
.cdc.cbaaacbbbbbbbaak
.dc..baaacccbbbwwww
.....baacdcbaaccc
.d..abbaacbaabbdc
.dc.abbaabaabbdca
cdcbbaacbbbaaaca
.bbbbaaaabbbbba
....baa...aa.ba
...bbad..ba..bad
...add...dd..add)"},
                                // 004 Aquafin
                                {4, 0x285693, 0x29a5da, 0x8ee6f7, 0xffce63, R"(
....cccc
...cwwbbc...cc
..cwbbbbbc.cc
..cbbccbbcbbbb
.cbbccccbbbbbbb
.cbbccbbabbkwbb
.cbbbbbaabbkkbba
..aaabaacbbcccc
cc.dddddacccd
.ccbbbabbbbbc
..cbaa..abcbbc
..cc....cc.ccc)"},
                                // 005 Maritort
                                {5, 0x146279, 0x14b9ac, 0x91f1db, 0xff7968, R"(
...d....d
..dd.d.dd...cc
...dddddd..ccw
..ddbbbbdd.cc
.cdbbccaabd.bbb
.bbbcaabcabbbbbb
.abcaabccabbckbbb
c.abbbbbbaabkkbbbc
cc.aaaaaaaabbcccc
..ddddddddacccca
..abbbbaabbcaca
..bba.aa.bba.bb
.cccc...cccc.ccc)"},
                                // 006 Tidalisk
                                {6, 0x172e66, 0x305bb2, 0x31d9f0, 0xc6f6ff, R"(
.......d
...c..dcd...c
..dcd.dcbd.dc...d
..dccdccbcdcc..dc
..bcbbccbbcb..dcb
..abbabbabbbabbbbc
.bbcbbbcbbaabbbcca
.bbabbabbbbbabbdkbbb
.abcbbbcbbbaaabccbbb
c.aaaaaaaaaabbbbbddd
cc.bbbccbbbbaccccc
.acaaaaaababbacaa
..bbbbbaabbabbba
..bbaa....aabbaa
.ddcad....ddcadd)"},
                                // 007 Thornbud
                                {7, 0x337553, 0x75bf45, 0xc5e962, 0xff849d, R"(
...........d
......bb..ddd..cc
.......cbddcddcb
........badddbb
.........bcccbb
....c...bbbwkbb
...cb...abbkkbbw
....bb..abbbwwwk
...bcccbbbbww
...bbbcbbabw
...abbaabaa
...ba.a..ba
...a..a..a)"},
                                // 008 Briarhart
                                {8, 0x235340, 0x439656, 0x9bd944, 0xe2b570, R"(
........d....d
......d.d...dd..d
.......ddd...ddd
....d...dd..dd
.....dd..d.dd..cc
.......dbbbbbbc
.....ccbbccbbbbb
......abbbccwkbb
.....cbbcabbbbbbwa
.cc..bbcbcabwwww
..bbbbabbcbcb
..bccbbbabab
..bbbbbaaba
..ab.aa..ba
..ba..a..ab
..a...a..aa)"},
                                // 009 Elderbloom
                                {9, 0x184a50, 0x248a6b, 0xb3ea72, 0xffb6d1, R"(
....dd.......dd...d
..cdddc...d.dddc.ddd
...ccc...dd..ccccc
.dd..ac..cca.ca..dd
.ddccaacc.aaac..ddd
.....dd.accacacca
......dd.aaabaa..cc
........bcbbbbbbc
......ccbbccbbbbb
.......abbabcwkbbb
......cabbcabcbbbba
..c...bcabcabwwwc
.ccbbbbbccabcccca
..bbccbbbbcabaac
..bacacbbaaabac
..baa.aaa..bab
..ab..aa...aba
..ac...a...acb
..cc...c...ccc)"},
                                // 010 Nibblemouse
                                {10, 0x754034, 0xb77449, 0xeebb82, 0x93d64e, R"(
......bbb
.....bcccb...bb
..d..bccbb..bcb
..dd..bbbbbbbb
...ddd.bbbbwkbb
....ddbbbbbkbbbck
.c..bbbbbbcccccc
c..bbccbbbcccww
.c.abbbbbacccww
..caabbbaabb
....cc...ccc)"},
                                // 011 Gnawmaw
                                {11, 0x5a3529, 0xa26838, 0xe7a64b, 0xdbc293, R"(
.......bbb...bb
......bcccb.bccb
..cc..bcabbbbbbb
.cbbcc.bbbaabbabb
.cababcbbbbwkbwkb
.bababcbabbkkbkkbdk
.cbcbbabbbdddddddd
.cabacbcabdddwww
.aaababcabddawww
..aaccccaaaba
...abbaa..bbb
...ddda..ddda)"},
                                // 012 Cindermite
                                {12, 0x201e34, 0x47314c, 0xff651d, 0xffdc45, R"(
....d
...cdc....c...c
..ccdc....a..a
.bacccaab.aaa
.baccdcabbbbb
.abdddbaabccbb
.aaaaaaaabdkba
..abaaaabaaa
.a..a..a..a
.a.a..a...a)"},
                                // 013 Ashcrawler
                                {13, 0x292335, 0x554554, 0xfb4923, 0xffb129, R"(
..b...b....b
.bbb.bbb..bb...a
.bbbcbcbbcbcbb.a
.abbcbbbcbbbcba
.abdcabbcbbabbbb
.bcbacbacbaabddab
.ababbcbaabaaddbbba
..aaaaaabaaabbaaac
.ab..ab.aba..acc
.ac..ac..ac...a)"},
                                // 014 Webblip
                                {14, 0x522969, 0x9355bd, 0xd99eec, 0x75ebeb, R"(
.....cccc
...ccbbbbbc
..cbbcccbbbb
..bbwwbbwwbb
.abwwkkwwkkbb
.abbwkkbwkkba
..abddbbddba
..babbaabbaa
.b.ab.aa.ba.b
.d.d..d..d..d)"},
                                // 015 Silktalon
                                {15, 0x40275e, 0x824eb4, 0xc498ed, 0xefdbff, R"(
.dd...........d
.dddd........dd
..dccdd....ddcd
.ddccdcd..dcdd
..ddcbccddccd
...dccbbbcbd
.ddddcbbbbbba
..ddcabbddbdba
...dabbabkakbb
..baaaaabbccba
.b.ab.a.aaaab.b
.a.ab.a..a..b.a
.a.a..a..a..a.a
.d.d..d..d..d.d)"},
                                // 016 Peepwing
                                {16, 0xb15a29, 0xf7b52c, 0xffeb66, 0xff882b, R"(
.....c.c
......ccb
....cccccb
...cbccckcb
...bbbcckkbd
.b.bccbbbddd
..bccbcwww
..abbcwwwww
...abbbwww
.....d..d
....dd..dd)"},
                                // 017 Skyruffle
                                {17, 0x304891, 0x4a99e3, 0xffda44, 0xff8f3b, R"(
..bbb...b
...abbbbbbb
.....acccbbb
.....bbcccbbb
.b..bbbcbbwkbc
.abbbbbbcbkkbdd
..abccbbbcwww
..aabccbbcccc
..aabbbaabcc
.a...aaabbc
......d..d
.....dd..dd)"},
                                // 018 Stormplume
                                {18, 0x26366c, 0x496db7, 0x91daef, 0xffda3d, R"(
...c..........a
...bc.....bbbb
...bbcb.....cccba
...abbbb...bbccbb
...acbbcbbabbadkbbd
....acbbbcbbbbbbddd
.d..aabbbcbbcccd
.ddd..aaaabbccca
..dddaaaaaabcca
.daabbbbbbaaab
.dd...aaaadd.d
...d.....dd.dd)"},
                                // 019 Puddlepop
                                {19, 0x165ba9, 0x298de5, 0x47dcf2, 0xc7f7fc, R"(
.......c
......cc
.....cdc
....cddbc
...cddbbbc
..cddcbbbbc
..cdbkwbbkwb
..cbbkkbbkkb
.bbbcbbaabbcb
.bbbbccccbbba
..aaaaabaaaa)"},
                                // 020 Bubblisk
                                {20, 0x244581, 0x377ed5, 0x54dbce, 0xaef4ff, R"(
..ddd......d
.dww.d....dwd
.d...d.....d
..ddd...ccbbbb
......ccbdbbbbc
......cbdbbkwbbc
.b....abbbbkkbbbd
cb...cabbcccccccc
cb..cbbbdddcc..d
.bbbbbcbdccba.dwd
..aaaabab.ab...d
.....ccc..ccc)"},
                                // 021 Pebblit
                                {21, 0x454059, 0x77758a, 0xb8b6bc, 0x67f2e5, R"(
....cccc
..cccccbb
.cccbbbbbb
.cbdbbbdbba
.bdwdbdwdbb
.abdbbbdbba
..abbabbaa
...aaaaaa
..bb...bb
..aa...aa)"},
                                // 022 Craggle
                                {22, 0x3b3651, 0x69657a, 0xb8a9a0, 0xffbb56, R"(
......ccccc
..cc.cccbbbb.cc
.ccbbbbbbbbbbccc
.cbbbaadbadabbbc
.abbaabbabbabbaa
.aaabbbaaabbbaaa
..a.abcccbba.a
.ccc.abbbba.cccc
.cccb.aaaabbccbb
.bbbbaabbbabbbba
.aaaa.bb.bb.aaa
....bba..abb
...ccba..abcc)"},
                                // 023 Slitheroot
                                {23, 0x276554, 0x52b64b, 0xb3df54, 0xf483ac, R"(
........dd
......dddddd
.....ddbccbdd
.....dbcbwkbd
......dbbkkbd
.....ddbcccbdd
......ddbbddd
.......abb
..c.....bb
.cb.cc..ba
..abbbbcca
...aaabbaa)"},
                                // 024 Thorncoil
                                {24, 0x133f3a, 0x277449, 0x8cce54, 0xff6755, R"(
......c...c
......bc.ccb
....c.bbbbbbcc
.....abbddaaddb
....c.abbbaabbba
.....caabbbccaaadd
......abbac....d
...c.cbabc
.c.baabac...c
.bc.aacbccccb
..abbbbaabbbba
.cbbbaacbbbaccc
..aaabbbbaaaa)"},
                                // 025 Zappit
                                {25, 0x584058, 0xe8a632, 0xffde57, 0x6ce5f0, R"(
....aa..aaa
...acca.acba
...accbbccba
....bcccccb
....bccwkckb
.d..bbckkccba
.dd.bcddcwcdd
..d.abddbbbba
...abbcccbcba
..daabbcccba
....aaabbbaa
....cba..bca)"},
                                // 026 Voltrix
                                {26, 0x203164, 0x3863b5, 0x51faff, 0xffde69, R"(
...d.....c...c
..dd....ab..bc
.dd.....acbbcb
..ddd...bbcbbbb
...d...abbdkbbda
..d....aabcbbbcca
..d.bcbacbaadd
..bbcbcbbaba
...bbabababa
..aba...b.ba
..ca....c.cb
..dd....d.dd)"},
                                // 027 Dustrat
                                {27, 0x764337, 0xde9951, 0xf7d385, 0xf58977, R"(
.....ccc...cc
....cdddc.cddc
....cdddbbbddc
.....cbbcccbb
.a...bbbcbwkb
.b..ccbbcbkkbc
.cb.bbbbcccccca
..babcccbbw
...abbbccca
....aaababa
....cc..ccc)"},
                                // 028 Burrowbeast
                                {28, 0x503843, 0x93604a, 0xe1aa64, 0xe4dfcb, R"(
...cc..cc
..cbbcbbccccc
.cbbaabbbbccbb
.cbaabbcbbaaaab
.aabbbbcbbbdkbbba
.bbbacbbabbbccccca
.bbbbabbaabbbwwa
.abaabbbaaaabbaa
.aaabbba.abbba
..cbbbaa.bbbba
...ddd...ddddd
..d.d.d.d.d.d)"},
                                // 029 Puffluff
                                {29, 0x817eb4, 0xb4c9f5, 0xfbf4f5, 0xffafcd, R"(
.......cc
....cccccc
...cccccccc
.ccccwcccccc.cc
.bccbccccccccc
..bcccakccakcb
...bcddccccdd
....bbcccccb
.....bbbbbb
.....a...a)"},
                                // 030 Cloudoodle
                                {30, 0x4857a4, 0x86bde5, 0xe8f6fa, 0xffd486, R"(
....ccccccc
...cbcccccbc
...cc..bbcbb
.......cccbccc
..cccccccccccbc
.cbcccccbcdkccc
.bcbbcccbbkkcbca
..cbcbccccccccb
..bbccccbbbbbba
...babbccccba
..aa...bbbb.a
..bb...a..a.bb)"},
                                // 031 Mosskip
                                {31, 0x285441, 0x469d56, 0x92d841, 0xffc046, R"(
.....bb..bb
....bwkbbwkb
..ccbwkbwkbb
.ccccbbbbbbbc
.bcbcbbbaaaab
..bbbcdddddc
.bbabbcdddba
.ababbbccaba
.ccc.cc..ccc)"},
                                // 032 Fernox
                                {32, 0x124e49, 0x318960, 0x9cd346, 0xffac36, R"(
.....cc..cc
....cbdbcbdc
.....bkbbbkbb
..cc.abbbbbbc
..cbccbaaaabc
...bccbbbccb
..bbabccbcba
.cbabbcbbaabc
.bba.aabbbaba
..abc.bba.bba
..bb..cc..ccb
.ccc......ccc)"},
                                // 033 Bloomant
                                {33, 0x164a50, 0x2f9267, 0xa8df56, 0xff828b, R"(
..dd..........dd
.ddwd..bb.bb.ddwd
..dd..cdkcdkc.dd
.cbcc.bbbbbbbccb
..bcbbbcaaaacbb
.ccbbabbbbbbabc
.bbaabcccbbcbba
.aa.bbbccccbaaa
.bbbbbabbbbaabb
.bbaa..aaab.abba
.abbb..cbba..bba
.cccc..cccc.cccc)"},
                                // 034 Embermole
                                {34, 0x49253f, 0x8d4450, 0xfa6727, 0xffdc5a, R"(
......bbb
....bbbbbbb
...bbccbbbba
..abbbaakbbc
..abbbbaabbbd
..aaabbbbaaa
...bbaabbba
..cccaa.ccc
..ddd...ddd
..d.d...d.d)"},
                                // 035 Magmole
                                {35, 0x302237, 0x604249, 0xe34326, 0xffb631, R"(
....c....c
...bcb.bbcbb
..bcdcbbbcabb
.bbcaaccbbbccb
.baaabbcaadkaba
.acbbabcbaabbdcdc
.abcbbabbabbaddcccd
..abccbaaaabbaa
..bbbbbba.abbb
..abcbba..bcca
..cdcda...cdcd
.dd.dd....d.dd)"},
                                // 036 Glowbug
                                {36, 0x244279, 0x368ac7, 0x73e8ff, 0xffee74, R"(
..cc.....a.a
.cwwc..ccaa
..cwc.cccbb
...cccccbwkb
..cabbbabkkb
.cdddbbaaab
.cdwddaa.a
..cdda.a
...cc)"},
                                // 037 Lumimoth
                                {37, 0x303671, 0x5886e5, 0x68e3f2, 0xfff666, R"(
.cc...a...a...cc
.cwcc..a.a..ccwc
.ccbbc.bbb.cbbcc
.bcdcbbdkdbbcdcb
..bcdbbaaabbdcb
...bbcbdcdbcbb
..cbccbadabccbc
.bbdcbadcdabcdbb
.bccbb.bad.bbccb
..bb...ada...bb
.......cdc)"},
                                // 038 Sporell
                                {38, 0x85344b, 0xd8463c, 0xff9b66, 0xffe4a2, R"(
.....ccc
...ccwwbb
..cbbwwbbb
.cwwbbbbwwb
.bwwbcbbwwb
.abbbbbbbba
..aaddddaa
...dkddkd
...dddddd
....daad
...dd..dd)"},
                                // 039 Mushmourn
                                {39, 0x35263e, 0x724451, 0xab6174, 0x9dffba, R"(
...d...aaa
.....aabbbaa
..d.abbccbbba
...abccbbdbbaa
..abbdbbbbbbaaa
.aaaaaabbbaaaaaa
....dbaddaddab.d
..a.abbbbbba..a
..baaabcaba.aba
...aabacbbaabb
.....abbaba
....bbabaaba
...bba...abbba
..aa.......aaa)"}};
} // namespace johnmon
