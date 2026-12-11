/* gematria_ui.h -- generated from module.json. Do not hand-edit. */
#ifndef GEMATRIA_UI_H
#define GEMATRIA_UI_H

#define GMT_CHAIN_PARAMS \
    "[{\"key\":\"mode\",\"name\":\"Mode\",\"type\":\"enum\",\"default\":\"Brew\"," \
    "\"options\":[\"Brew\",\"Decoder Ring\",\"Wraith\"]},{\"key\":\"shape\",\"nam" \
    "e\":\"Shape\",\"type\":\"enum\",\"default\":\"Sine\",\"options\":[\"Sine\"," \
    "\"Triangle\",\"Square\"]},{\"key\":\"fmode\",\"name\":\"Filt Mode\",\"type\"" \
    ":\"enum\",\"default\":\"Swept\",\"options\":[\"Static\",\"Swept\",\"Dynamic" \
    "\"]},{\"key\":\"decoder\",\"name\":\"Decoder\",\"type\":\"enum\",\"default\"" \
    ":\"Warm\",\"options\":[\"Clean\",\"Warm\",\"Worn\",\"Buried\",\"Lost\"]},{\"" \
    "key\":\"pattern\",\"name\":\"Pattern\",\"type\":\"enum\",\"default\":\"Fwd\"" \
    ",\"options\":[\"Fwd\",\"Rev\",\"Pend\",\"Step\",\"Stutr\"]},{\"key\":\"envmo" \
    "de\",\"name\":\"Env\",\"type\":\"enum\",\"default\":\"Analog\",\"options\":[" \
    "\"Analog\",\"Adaptive\",\"Combo\"]},{\"key\":\"topology\",\"name\":\"Circuit" \
    "\",\"type\":\"enum\",\"default\":\"Off\",\"options\":[\"Off\",\"Clean\",\"Tu" \
    "be\",\"FET\",\"VCA\",\"Optical\",\"Diode\"]},{\"key\":\"depth\",\"name\":\"D" \
    "epth\",\"type\":\"float\",\"min\":0,\"max\":1,\"default\":0.55},{\"key\":\"r" \
    "ate\",\"name\":\"Rate\",\"type\":\"float\",\"min\":0,\"max\":1,\"default\":0" \
    ".1},{\"key\":\"tone\",\"name\":\"Tone\",\"type\":\"float\",\"min\":0,\"max\"" \
    ":1,\"default\":0.25},{\"key\":\"reso\",\"name\":\"Reso\",\"type\":\"float\"," \
    "\"min\":0,\"max\":1,\"default\":0.45},{\"key\":\"grit\",\"name\":\"Grit\",\"" \
    "type\":\"float\",\"min\":0,\"max\":1,\"default\":0.2},{\"key\":\"mix\",\"nam" \
    "e\":\"Mix\",\"type\":\"float\",\"min\":0,\"max\":1,\"default\":0.5},{\"key\"" \
    ":\"tape\",\"name\":\"Tape\",\"type\":\"float\",\"min\":0,\"max\":1,\"default" \
    "\":0.5},{\"key\":\"output\",\"name\":\"Output\",\"type\":\"float\",\"min\":0" \
    ",\"max\":1,\"default\":0.7},{\"key\":\"sens\",\"name\":\"Sens\",\"type\":\"f" \
    "loat\",\"min\":0,\"max\":1,\"default\":0.55},{\"key\":\"dynamics\",\"name\":" \
    "\"Dynamics\",\"type\":\"float\",\"min\":0,\"max\":1,\"default\":0.0},{\"key" \
    "\":\"basscut\",\"name\":\"Bass Cut\",\"type\":\"float\",\"min\":0,\"max\":1," \
    "\"default\":0.0},{\"key\":\"makeup\",\"name\":\"Makeup\",\"type\":\"float\"," \
    "\"min\":0,\"max\":1,\"default\":0.5},{\"key\":\"metre_num\",\"name\":\"Metre" \
    " Num\",\"type\":\"int\",\"min\":1,\"max\":64,\"default\":7,\"step\":1},{\"ke" \
    "y\":\"metre_den\",\"name\":\"Metre Den\",\"type\":\"int\",\"min\":1,\"max\":" \
    "64,\"default\":8,\"step\":1},{\"key\":\"slot1_src\",\"name\":\"S1 Src\",\"ty" \
    "pe\":\"enum\",\"options\":[\"None\",\"ClkA\",\"ClkB\",\"S/H\",\"Env\"]},{\"k" \
    "ey\":\"slot1_dst\",\"name\":\"S1 Dst\",\"type\":\"enum\",\"options\":[\"None" \
    "\",\"Depth\",\"Rate\",\"Tone\",\"Grit\",\"Mix\",\"Dyn\",\"Verb\",\"Echo\"]}," \
    "{\"key\":\"slot1_amt\",\"name\":\"S1 Amt\",\"type\":\"float\",\"min\":0,\"ma" \
    "x\":1,\"default\":0.0},{\"key\":\"slot2_src\",\"name\":\"S2 Src\",\"type\":" \
    "\"enum\",\"options\":[\"None\",\"ClkA\",\"ClkB\",\"S/H\",\"Env\"]},{\"key\":" \
    "\"slot2_dst\",\"name\":\"S2 Dst\",\"type\":\"enum\",\"options\":[\"None\",\"" \
    "Depth\",\"Rate\",\"Tone\",\"Grit\",\"Mix\",\"Dyn\",\"Verb\",\"Echo\"]},{\"ke" \
    "y\":\"slot2_amt\",\"name\":\"S2 Amt\",\"type\":\"float\",\"min\":0,\"max\":1" \
    ",\"default\":0.0},{\"key\":\"slot3_src\",\"name\":\"S3 Src\",\"type\":\"enum" \
    "\",\"options\":[\"None\",\"ClkA\",\"ClkB\",\"S/H\",\"Env\"]},{\"key\":\"slot" \
    "3_dst\",\"name\":\"S3 Dst\",\"type\":\"enum\",\"options\":[\"None\",\"Depth" \
    "\",\"Rate\",\"Tone\",\"Grit\",\"Mix\",\"Dyn\",\"Verb\",\"Echo\"]},{\"key\":" \
    "\"slot3_amt\",\"name\":\"S3 Amt\",\"type\":\"float\",\"min\":0,\"max\":1,\"d" \
    "efault\":0.0},{\"key\":\"slot4_src\",\"name\":\"S4 Src\",\"type\":\"enum\"," \
    "\"options\":[\"None\",\"ClkA\",\"ClkB\",\"S/H\",\"Env\"]},{\"key\":\"slot4_d" \
    "st\",\"name\":\"S4 Dst\",\"type\":\"enum\",\"options\":[\"None\",\"Depth\"," \
    "\"Rate\",\"Tone\",\"Grit\",\"Mix\",\"Dyn\",\"Verb\",\"Echo\"]},{\"key\":\"sl" \
    "ot4_amt\",\"name\":\"S4 Amt\",\"type\":\"float\",\"min\":0,\"max\":1,\"defau" \
    "lt\":0.0},{\"key\":\"slot5_src\",\"name\":\"S5 Src\",\"type\":\"enum\",\"opt" \
    "ions\":[\"None\",\"ClkA\",\"ClkB\",\"S/H\",\"Env\"]},{\"key\":\"slot5_dst\"," \
    "\"name\":\"S5 Dst\",\"type\":\"enum\",\"options\":[\"None\",\"Depth\",\"Rate" \
    "\",\"Tone\",\"Grit\",\"Mix\",\"Dyn\",\"Verb\",\"Echo\"]},{\"key\":\"slot5_am" \
    "t\",\"name\":\"S5 Amt\",\"type\":\"float\",\"min\":0,\"max\":1,\"default\":0" \
    ".0},{\"key\":\"slot6_src\",\"name\":\"S6 Src\",\"type\":\"enum\",\"options\"" \
    ":[\"None\",\"ClkA\",\"ClkB\",\"S/H\",\"Env\"]},{\"key\":\"slot6_dst\",\"name" \
    "\":\"S6 Dst\",\"type\":\"enum\",\"options\":[\"None\",\"Depth\",\"Rate\",\"T" \
    "one\",\"Grit\",\"Mix\",\"Dyn\",\"Verb\",\"Echo\"]},{\"key\":\"slot6_amt\",\"" \
    "name\":\"S6 Amt\",\"type\":\"float\",\"min\":0,\"max\":1,\"default\":0.0}]"

#define GMT_UI_HIERARCHY \
    "{\"modes\":null,\"levels\":{\"Performance\":{\"label\":\"Performance\",\"kno" \
    "bs\":[\"mode\",\"depth\",\"rate\",\"tone\",\"reso\",\"grit\",\"mix\",\"outpu" \
    "t\"],\"params\":[{\"key\":\"mode\",\"label\":\"Mode\",\"type\":\"enum\",\"op" \
    "tions\":[\"Brew\",\"Decoder Ring\",\"Wraith\"],\"default\":\"Brew\"},{\"key" \
    "\":\"depth\",\"label\":\"Depth\",\"type\":\"float\",\"min\":0,\"max\":1,\"de" \
    "fault\":0.55},{\"key\":\"rate\",\"label\":\"Rate\",\"type\":\"float\",\"min" \
    "\":0,\"max\":1,\"default\":0.1},{\"key\":\"tone\",\"label\":\"Tone\",\"type" \
    "\":\"float\",\"min\":0,\"max\":1,\"default\":0.25},{\"key\":\"reso\",\"label" \
    "\":\"Reso\",\"type\":\"float\",\"min\":0,\"max\":1,\"default\":0.45},{\"key" \
    "\":\"grit\",\"label\":\"Grit\",\"type\":\"float\",\"min\":0,\"max\":1,\"defa" \
    "ult\":0.2},{\"key\":\"mix\",\"label\":\"Mix\",\"type\":\"float\",\"min\":0," \
    "\"max\":1,\"default\":0.5},{\"key\":\"output\",\"label\":\"Output\",\"type\"" \
    ":\"float\",\"min\":0,\"max\":1,\"default\":0.7}]},\"Clock\":{\"label\":\"Clo" \
    "ck\",\"knobs\":[\"shape\",\"fmode\",\"decoder\",\"tape\",\"pattern\",\"metre" \
    "_num\",\"metre_den\",\"topology\"],\"params\":[{\"key\":\"shape\",\"label\":" \
    "\"Shape\",\"type\":\"enum\",\"options\":[\"Sine\",\"Triangle\",\"Square\"]," \
    "\"default\":\"Sine\"},{\"key\":\"fmode\",\"label\":\"Filt Mode\",\"type\":\"" \
    "enum\",\"options\":[\"Static\",\"Swept\",\"Dynamic\"],\"default\":\"Swept\"}" \
    ",{\"key\":\"decoder\",\"label\":\"Decoder\",\"type\":\"enum\",\"options\":[" \
    "\"Clean\",\"Warm\",\"Worn\",\"Buried\",\"Lost\"],\"default\":\"Warm\"},{\"ke" \
    "y\":\"tape\",\"label\":\"Tape\",\"type\":\"float\",\"min\":0,\"max\":1,\"def" \
    "ault\":0.5},{\"key\":\"pattern\",\"label\":\"Pattern\",\"type\":\"enum\",\"o" \
    "ptions\":[\"Fwd\",\"Rev\",\"Pend\",\"Step\",\"Stutr\"],\"default\":\"Fwd\"}," \
    "{\"key\":\"metre_num\",\"label\":\"Metre Num\",\"type\":\"int\",\"min\":1,\"" \
    "max\":64,\"default\":7,\"step\":1},{\"key\":\"metre_den\",\"label\":\"Metre " \
    "Den\",\"type\":\"int\",\"min\":1,\"max\":64,\"default\":8,\"step\":1},{\"key" \
    "\":\"topology\",\"label\":\"Circuit\",\"type\":\"enum\",\"options\":[\"Off\"" \
    ",\"Clean\",\"Tube\",\"FET\",\"VCA\",\"Optical\",\"Diode\"],\"default\":\"Off" \
    "\"}]},\"Compressor\":{\"label\":\"Compressor\",\"knobs\":[\"sens\",\"dynamic" \
    "s\",\"envmode\",\"topology\",\"basscut\",\"makeup\",\"reso\",\"tone\"],\"par" \
    "ams\":[{\"key\":\"sens\",\"label\":\"Sens\",\"type\":\"float\",\"min\":0,\"m" \
    "ax\":1,\"default\":0.55},{\"key\":\"dynamics\",\"label\":\"Dynamics\",\"type" \
    "\":\"float\",\"min\":0,\"max\":1,\"default\":0.0},{\"key\":\"envmode\",\"lab" \
    "el\":\"Env\",\"type\":\"enum\",\"options\":[\"Analog\",\"Adaptive\",\"Combo" \
    "\"],\"default\":\"Analog\"},{\"key\":\"topology\",\"label\":\"Circuit\",\"ty" \
    "pe\":\"enum\",\"options\":[\"Off\",\"Clean\",\"Tube\",\"FET\",\"VCA\",\"Opti" \
    "cal\",\"Diode\"],\"default\":\"Off\"},{\"key\":\"basscut\",\"label\":\"Bass " \
    "Cut\",\"type\":\"float\",\"min\":0,\"max\":1,\"default\":0.0},{\"key\":\"mak" \
    "eup\",\"label\":\"Makeup\",\"type\":\"float\",\"min\":0,\"max\":1,\"default" \
    "\":0.5},{\"key\":\"reso\",\"label\":\"Reso\",\"type\":\"float\",\"min\":0,\"" \
    "max\":1,\"default\":0.45},{\"key\":\"tone\",\"label\":\"Tone\",\"type\":\"fl" \
    "oat\",\"min\":0,\"max\":1,\"default\":0.25}]},\"Matrix\":{\"label\":\"Matrix" \
    "\",\"knobs\":[\"slot1_src\",\"slot1_dst\",\"slot1_amt\",\"slot2_src\",\"slot" \
    "2_dst\",\"slot2_amt\",\"slot3_src\",\"slot3_dst\",\"slot3_amt\",\"slot4_src" \
    "\",\"slot4_dst\",\"slot4_amt\",\"slot5_src\",\"slot5_dst\",\"slot5_amt\",\"s" \
    "lot6_src\",\"slot6_dst\",\"slot6_amt\"],\"params\":[{\"key\":\"slot1_src\"," \
    "\"label\":\"S1 Src\",\"type\":\"enum\",\"options\":[\"None\",\"ClkA\",\"ClkB" \
    "\",\"S/H\",\"Env\"]},{\"key\":\"slot1_dst\",\"label\":\"S1 Dst\",\"type\":\"" \
    "enum\",\"options\":[\"None\",\"Depth\",\"Rate\",\"Tone\",\"Grit\",\"Mix\",\"" \
    "Dyn\",\"Verb\",\"Echo\"]},{\"key\":\"slot1_amt\",\"label\":\"S1 Amt\",\"type" \
    "\":\"float\",\"min\":0,\"max\":1,\"default\":0.0},{\"key\":\"slot2_src\",\"l" \
    "abel\":\"S2 Src\",\"type\":\"enum\",\"options\":[\"None\",\"ClkA\",\"ClkB\"," \
    "\"S/H\",\"Env\"]},{\"key\":\"slot2_dst\",\"label\":\"S2 Dst\",\"type\":\"enu" \
    "m\",\"options\":[\"None\",\"Depth\",\"Rate\",\"Tone\",\"Grit\",\"Mix\",\"Dyn" \
    "\",\"Verb\",\"Echo\"]},{\"key\":\"slot2_amt\",\"label\":\"S2 Amt\",\"type\":" \
    "\"float\",\"min\":0,\"max\":1,\"default\":0.0},{\"key\":\"slot3_src\",\"labe" \
    "l\":\"S3 Src\",\"type\":\"enum\",\"options\":[\"None\",\"ClkA\",\"ClkB\",\"S" \
    "/H\",\"Env\"]},{\"key\":\"slot3_dst\",\"label\":\"S3 Dst\",\"type\":\"enum\"" \
    ",\"options\":[\"None\",\"Depth\",\"Rate\",\"Tone\",\"Grit\",\"Mix\",\"Dyn\"," \
    "\"Verb\",\"Echo\"]},{\"key\":\"slot3_amt\",\"label\":\"S3 Amt\",\"type\":\"f" \
    "loat\",\"min\":0,\"max\":1,\"default\":0.0},{\"key\":\"slot4_src\",\"label\"" \
    ":\"S4 Src\",\"type\":\"enum\",\"options\":[\"None\",\"ClkA\",\"ClkB\",\"S/H" \
    "\",\"Env\"]},{\"key\":\"slot4_dst\",\"label\":\"S4 Dst\",\"type\":\"enum\"," \
    "\"options\":[\"None\",\"Depth\",\"Rate\",\"Tone\",\"Grit\",\"Mix\",\"Dyn\"," \
    "\"Verb\",\"Echo\"]},{\"key\":\"slot4_amt\",\"label\":\"S4 Amt\",\"type\":\"f" \
    "loat\",\"min\":0,\"max\":1,\"default\":0.0},{\"key\":\"slot5_src\",\"label\"" \
    ":\"S5 Src\",\"type\":\"enum\",\"options\":[\"None\",\"ClkA\",\"ClkB\",\"S/H" \
    "\",\"Env\"]},{\"key\":\"slot5_dst\",\"label\":\"S5 Dst\",\"type\":\"enum\"," \
    "\"options\":[\"None\",\"Depth\",\"Rate\",\"Tone\",\"Grit\",\"Mix\",\"Dyn\"," \
    "\"Verb\",\"Echo\"]},{\"key\":\"slot5_amt\",\"label\":\"S5 Amt\",\"type\":\"f" \
    "loat\",\"min\":0,\"max\":1,\"default\":0.0},{\"key\":\"slot6_src\",\"label\"" \
    ":\"S6 Src\",\"type\":\"enum\",\"options\":[\"None\",\"ClkA\",\"ClkB\",\"S/H" \
    "\",\"Env\"]},{\"key\":\"slot6_dst\",\"label\":\"S6 Dst\",\"type\":\"enum\"," \
    "\"options\":[\"None\",\"Depth\",\"Rate\",\"Tone\",\"Grit\",\"Mix\",\"Dyn\"," \
    "\"Verb\",\"Echo\"]},{\"key\":\"slot6_amt\",\"label\":\"S6 Amt\",\"type\":\"f" \
    "loat\",\"min\":0,\"max\":1,\"default\":0.0}]}}}"

#endif /* GEMATRIA_UI_H */
