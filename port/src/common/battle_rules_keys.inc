/* Which of the game's things reads which row of the linked remake's battle tables: names as keys (port/remake_names.h).
 * Included by battle_rules_data_pc.c only. */
/* an enemy's level, by its kind */
static const KindKey kLevels[] = {
    {UNIT_GOOMBA, 0, "#h93ce4c56f591b822"}, {UNIT_PARAGOOMBA, 0, "#h3a5569cbecf6b682"},
    {UNIT_SPIKY_GOOMBA, 0, "#h23434e41a1226e5f"}, {UNIT_SPINIA, 0, "#h947f328e4646bdfe"},
    {UNIT_SPANIA, 0, "#h695e2487b9555076"}, {UNIT_LORD_CRUMP_PROLOGUE, 0, "#h488250a7dfafbb81"},
    {UNIT_GUS, 0, "#ha906cf544cdfefb4"}, {UNIT_BLOOPER, 0, "#ha222b45c8795b116"},
    {UNIT_BLOOPER_LEFT_TENTACLE, 0, "#hf3e9ec741f2ce627"}, {UNIT_BLOOPER_RIGHT_TENTACLE, 0, "#hb3642cb3c1f355ba"},
    {UNIT_KOOPATROL, 0, "#h9bc87217b784a1bf"}, {UNIT_MAGIKOOPA, 0, "#h9808b5bc24ddf396"},
    {UNIT_MAGIKOOPA_CLONE, 0, "#h4fd6ee9ee7d68d56"}, {UNIT_KOOPA_TROOPA, 0, "#ha529efdcac438eef"},
    {UNIT_PARATROOPA, 0, "#hc3d80a2a44f40edf"}, {UNIT_FUZZY, 0, "#hbea814749b58eae9"},
    {UNIT_DULL_BONES, 0, "#h2787b271d24a9f26"}, {UNIT_BALD_CLEFT, 0, "#hc646550a49d404c8"},
    {UNIT_BRISTLE, 0, "#hc28dd28804138312"}, {UNIT_GOLD_FUZZY, 0, "#h7b4a9f1ba7273ed4"},
    {UNIT_FUZZY_HORDE, 0, "#h386e68119b9dd60b"}, {UNIT_RED_BONES, 0, "#hf2512e7306ccce82"},
    {UNIT_HOOKTAIL, 0, "#hb8b93bc5486ab02d"}, {UNIT_DARK_PUFF, 0, "#hac2f8e163fb9d3c0"},
    {UNIT_PALE_PIRANHA, 0, "#hb421a443f79b97b1"}, {UNIT_CLEFT, 0, "#h1441a3861606c640"},
    {UNIT_PIDER, 0, "#h854a241b17a19854"}, {UNIT_X_NAUT, 0, "#h10f7937ba59c1820"},
    {UNIT_YUX, 0, "#h10bbc935970d2060"}, {UNIT_MINI_YUX, 0, "#h4a0c2cd7fa9b5492"},
    {UNIT_BELDAM_CHAPTER2, 0, "#h28a598af32e01e07"}, {UNIT_MARILYN_CHAPTER2, 0, "#hb98efa66925b18b2"},
    {UNIT_VIVIAN_CHAPTER2, 0, "#he1787366736bb3b3"}, {UNIT_MAGNUS, 0, "#h3aadcea0ac705030"},
    {UNIT_X_FIST, 0, "#h1bf3caa8dd333d08"}, {UNIT_GOOMBA_GLITZVILLE, 0, "#h4619a11087d05eef"},
    {UNIT_KP_KOOPA, 0, "#h997421cbb2315c49"}, {UNIT_KP_PARATROOPA, 0, "#h039dbeb999805599"},
    {UNIT_POKEY, 0, "#h9541a98eeef4bad9"}, {UNIT_LAKITU, 0, "#hb313711dae0b123c"},
    {UNIT_SPINY, 0, "#h383ffa4167a73d31"}, {UNIT_HYPER_BALD_CLEFT, 0, "#hf549b0b2646f947d"},
    {UNIT_BOB_OMB, 0, "#h5e974b09c9151d3b"}, {UNIT_BANDIT, 0, "#ha7b412bb370ee6ee"},
    {UNIT_BIG_BANDIT, 0, "#h034e458f4e02c9d0"}, {UNIT_RED_SPIKY_BUZZY, 0, "#h865d709492eebfd2"},
    {UNIT_SHADY_KOOPA, 0, "#h8b58a9a952d8c779"}, {UNIT_SHADY_PARATROOPA, 0, "#hffee84af55faaa6c"},
    {UNIT_RED_MAGIKOOPA, 0, "#h2b4766c65ecd303a"}, {UNIT_RED_MAGIKOOPA_CLONE, 0, "#hda7fe31adbdbf9c2"},
    {UNIT_WHITE_MAGIKOOPA, 0, "#hd2f128eda694a824"}, {UNIT_WHITE_MAGIKOOPA_CLONE, 0, "#h1fa4578bce6d381c"},
    {UNIT_GREEN_MAGIKOOPA, 0, "#h22440bc436c4aa6a"}, {UNIT_GREEN_MAGIKOOPA_CLONE, 0, "#h194c5180e7bde972"},
    {UNIT_DARK_CRAW, 0, "#h3c64fb0947b10152"}, {UNIT_HAMMER_BRO, 0, "#h5d29bd0ef0af3184"},
    {UNIT_BOOMERANG_BRO, 0, "#h7641ce1d5a48eb10"}, {UNIT_FIRE_BRO, 0, "#h81fdadef1f8bade2"},
    {UNIT_RED_CHOMP, 0, "#ha2a759d2af058e24"}, {UNIT_DARK_KOOPATROL, 0, "#h46adf40c5a86dacf"},
    {UNIT_IRON_CLEFT_RED, 0, "#h0fb60d8dbd5cfc7f"}, {UNIT_IRON_CLEFT_GREEN, 0, "#h0f5554d8c500b6d7"},
    {UNIT_BOWSER_CHAPTER3, 0, "#h2ef9be612ba974e2"}, {UNIT_RAWK_HAWK, 0, "#h326bfc6b1b5733ec"},
    {UNIT_MACHO_GRUBBA, 0, "#h56e727e1f863e132"}, {UNIT_HYPER_GOOMBA, 0, "#h87b2c8109ff38b8b"},
    {UNIT_HYPER_PARAGOOMBA, 0, "#hcc82fff17720b5c9"}, {UNIT_HYPER_SPIKY_GOOMBA, 0, "#hf4fddffa784934e8"},
    {UNIT_CRAZEE_DAYZEE, 0, "#hc94921fba21254aa"}, {UNIT_AMAZY_DAYZEE, 0, "#h1887c90666daad16"},
    {UNIT_HYPER_CLEFT, 0, "#h49f0ef4645913685"}, {UNIT_BUZZY_BEETLE, 0, "#h3e72bf8555314eb7"},
    {UNIT_SPIKE_TOP, 0, "#hbdd3d7236ab90148"}, {UNIT_SWOOPER, 0, "#h9121ebcb8829f5f7"},
    {UNIT_BOO, 0, "#h71c93915c2836da1"}, {UNIT_ATOMIC_BOO, 0, "#h39efe3da6178549c"},
    {UNIT_DOOPLISS_CHAPTER4_FIGHT1, 0, "#hd3cfd3f461ed4356"},
    {UNIT_DOOPLISS_CHAPTER4_INVINCIBLE, 0, "#h423a85fe81b5666c"},
    {UNIT_DOOPLISS_CHAPTER4_FIGHT2, 0, "#h7728a3828bddb22f"}, {UNIT_GOOMBELLA_CHAPTER4, 0, "#h07cfccc9c2112899"},
    {UNIT_KOOPS_CHAPTER4, 0, "#h6a36f2039d08911c"}, {UNIT_YOSHI_CHAPTER4, 0, "#h679eb06e4b205d7e"},
    {UNIT_FLURRIE_CHAPTER4, 0, "#hdd18636807990c92"}, {UNIT_EMBER, 0, "#h229845f4cff6c73b"},
    {UNIT_LAVA_BUBBLE, 0, "#h92ea216dff89d9d5"}, {UNIT_GREEN_FUZZY, 0, "#h559adc03e0dbb805"},
    {UNIT_FLOWER_FUZZY, 0, "#hd53f71055b88ac8b"}, {UNIT_PUTRID_PIRANHA, 0, "#h9d9544a0d81d4ff2"},
    {UNIT_PARABUZZY, 0, "#h317ec7ead0bf15eb"}, {UNIT_BILL_BLASTER, 0, "#h3609244c0202a388"},
    {UNIT_BULLET_BILL, 0, "#h0f742a0a4f69ae34"}, {UNIT_BULKY_BOB_OMB, 0, "#h5b161e0523e76937"},
    {UNIT_CORTEZ, 0, "#h77ddebbb1ec52724"}, {UNIT_CORTEZ_SWORD, 0, "#hbfadff85f88c0f8e"},
    {UNIT_CORTEZ_HOOK, 0, "#h6a5447c7b8070800"}, {UNIT_CORTEZ_RAPIER, 0, "#hb578fa51cd3a9062"},
    {UNIT_CORTEZ_SABER, 0, "#h36cd6a091229f106"}, {UNIT_LORD_CRUMP_CHAPTER5, 0, "#h48824ea7dfafb81b"},
    {UNIT_X_NAUTS_CRUMP_FORMATION1, 0, "#h719d9cb4764d063f"},
    {UNIT_X_NAUTS_CRUMP_FORMATION2, 0, "#h719d9db4764d07f2"},
    {UNIT_X_NAUTS_CRUMP_FORMATION3, 0, "#h719d9eb4764d09a5"}, {UNIT_RUFF_PUFF, 0, "#h15f9c6f9184a8870"},
    {UNIT_POISON_POKEY, 0, "#h1b0b28eeb113aedd"}, {UNIT_SPIKY_PARABUZZY, 0, "#h03f0de78ec5556fc"},
    {UNIT_DARK_BOO, 0, "#h755d777b58bc606c"}, {UNIT_SMORG, 0, "#h7af0037dcfbed4e9"},
    {UNIT_SMORG_MIASMA_TENTACLE_A, 0, "#hc6a107d2170b57ba"}, {UNIT_SMORG_MIASMA_TENTACLE_B, 0, "#hc6a108d2170b596d"},
    {UNIT_SMORG_MIASMA_TENTACLE_C, 0, "#hc6a105d2170b5454"}, {UNIT_SMORG_MIASMA_CLAW, 0, "#hb8abede5c6b44f8d"},
    {UNIT_ICE_PUFF, 0, "#h3a430a722b7b9455"}, {UNIT_FROST_PIRANHA, 0, "#hb276fff4c4b16159"},
    {UNIT_MOON_CLEFT, 0, "#h737bff831906bdb0"}, {UNIT_Z_YUX, 0, "#h5f7f50a0153084d5"},
    {UNIT_MINI_Z_YUX, 0, "#he3970b0588abde17"}, {UNIT_X_YUX, 0, "#hf8695e3d3bd7f4f6"},
    {UNIT_MINI_X_YUX, 0, "#h4c994d4d3ac65ec8"}, {UNIT_X_NAUT_PHD, 0, "#hfed77e97900853c4"},
    {UNIT_ELITE_X_NAUT, 0, "#h640acd8ec2845bac"}, {UNIT_MAGNUS2_0, 0, "#hb4d76e565e06b523"},
    {UNIT_X_PUNCH, 0, "#hca8f55f04e589c5b"}, {UNIT_SWOOPULA, 0, "#h4e08ca06f4d5967e"},
    {UNIT_PHANTOM_EMBER, 0, "#hc5f796f56f9aa148"}, {UNIT_BOMBSHELL_BILL_BLASTER, 0, "#hd1611a8871daa290"},
    {UNIT_BOMBSHELL_BILL, 0, "#h8f05d2b1cd1c3c7c"}, {UNIT_CHAIN_CHOMP, 0, "#h227bce8cee551d6f"},
    {UNIT_DARK_WIZZERD, 0, "#h08c3859379756c68"}, {UNIT_DARK_WIZZERD_CLONE, 0, "#h514e9a6644588348"},
    {UNIT_DRY_BONES, 0, "#he04663bbbc42c4ba"}, {UNIT_DARK_BONES, 0, "#hf59525a8b530054e"},
    {UNIT_GLOOMTAIL, 0, "#he3189f6a9e1abce4"}, {UNIT_BELDAM_CHAPTER8, 0, "#h28a593af32e01588"},
    {UNIT_MARILYN_CHAPTER8, 0, "#hb98ef766925b1399"}, {UNIT_DOOPLISS_CHAPTER8, 0, "#hcb3965404d1fce4d"},
    {UNIT_DOOPLISS_CHAPTER8_MARIO, 0, "#h6dbc74fe9a67ed74"},
    {UNIT_DOOPLISS_CHAPTER8_GOOMBELLA, 0, "#h52464fa398ac8e22"},
    {UNIT_DOOPLISS_CHAPTER8_KOOPS, 0, "#h68379a460699b007"}, {UNIT_DOOPLISS_CHAPTER8_YOSHI, 0, "#h525c2a9dfb35f2d5"},
    {UNIT_DOOPLISS_CHAPTER8_FLURRIE, 0, "#h38bcccf6c55a951f"},
    {UNIT_DOOPLISS_CHAPTER8_VIVIAN, 0, "#h2faffb02dcd0f00e"},
    {UNIT_DOOPLISS_CHAPTER8_BOBBERY, 0, "#h380b640bafd3989d"},
    {UNIT_DOOPLISS_CHAPTER8_MS_MOWZ, 0, "#hfc0693ae13d07319"}, {UNIT_BOWSER_CHAPTER8, 0, "#h22d2ad68a819e575"},
    {UNIT_KAMMY_KOOPA, 0, "#h98e100ead3f01bb8"}, {UNIT_GRODUS, 0, "#h441afafdd264989f"},
    {UNIT_GRODUS_X, 0, "#h8b6b31c2f22aa0e3"}, {UNIT_SHADOW_QUEEN_PEACH, 0, "#h8371be37689dc75c"},
    {UNIT_SHADOW_QUEEN_INVINCIBLE, 0, "#h8820d1c75429a682"}, {UNIT_SHADOW_QUEEN_DEMON, 0, "#h16e4584cf3542d82"},
    {UNIT_SHADOW_QUEEN_LEFT_RIGHT_HAND, 0, "#h080060ebbfbbba6f"},
    {UNIT_SHADOW_QUEEN_DEAD_HANDS, 0, "#h6a7d17a4e694cff1"}, {UNIT_GLOOMBA, 0, "#h4fa8aab50d1fe79f"},
    {UNIT_PARAGLOOMBA, 0, "#h925e66266ef515dd"}, {UNIT_SPIKY_GLOOMBA, 0, "#hfeea93a3e2aa5354"},
    {UNIT_DARK_KOOPA, 0, "#hce0aa2462e0e4799"}, {UNIT_DARK_PARATROOPA, 0, "#hef95fd49bea2698c"},
    {UNIT_BADGE_BANDIT, 0, "#h54dc16919c1c0432"}, {UNIT_DARK_LAKITU, 0, "#h76992f860596f163"},
    {UNIT_SKY_BLUE_SPINY, 0, "#hcada77abac2aa9a2"}, {UNIT_WIZZERD, 0, "#h66f1609f32fe62a0"},
    {UNIT_PIRANHA_PLANT, 0, "#h1587cf67e3260a01"}, {UNIT_SPUNIA, 0, "#hee99a4d0cd1c0cca"},
    {UNIT_ARANTULA, 0, "#h0c86c70378b7bb5e"}, {UNIT_DARK_BRISTLE, 0, "#h044edd132ccd95f2"},
    {UNIT_POISON_PUFF, 0, "#had957007370c884b"}, {UNIT_SWAMPIRE, 0, "#h5612ad92f3d5ca6b"},
    {UNIT_BOB_ULK, 0, "#hf52a6a449a8e25ad"}, {UNIT_ELITE_WIZZERD, 0, "#hb29cf6723ff54d36"},
    {UNIT_ELITE_WIZZERD_CLONE, 0, "#hfb1e7b04c2525cb6"}, {UNIT_BONETAIL, 0, "#h4ec3b6f6621998ce"},
    {UNIT_TUTORIAL_GOOMBELLA, 0, "#h796c47cbe2a04aad"}, {UNIT_TUTORIAL_FRANKLY_B2, 0, "#h88c6eb7618dfc463"},
    {UNIT_TUTORIAL_FRANKLY_B3, 0, "#h62fbba46b8c2877d"}, {UNIT_TUTORIAL_FRANKLY_B4, 0, "#h6b9539ac3e3e4be3"},
    {UNIT_EPILOGUE_DOOPLISS_MARIO, 0, "#he2df09b7ddc59386"}, {UNIT_EPILOGUE_FLURRIE, 0, "#h705e86de41025c08"},
    {UNIT_EPILOGUE_BOO, 0, "#h6d7b0a14b9df28f4"}, {UNIT_EPILOGUE_ATOMIC_BOO, 0, "#hc7a988318a4be7dd"},
    {UNIT_EPILOGUE_MALE_TOAD, 0, "#h66413a21742e1a4b"}, {UNIT_EPILOGUE_FEMALE_TOAD, 0, "#heefdead86a62a888"},
};
/* the turns an enemy's attack puts to sleep (1), stops (2) or poisons (4) for */
static const KindKey kTurns[] = {
    {UNIT_BOWSER_CHAPTER3, 4, "#h94bb8bff88d1d891"}, {UNIT_CRAZEE_DAYZEE, 1, "#had1c11ad6dfc5d09"},
    {UNIT_AMAZY_DAYZEE, 1, "#hfc7494ac98144dbd"}, {UNIT_PUTRID_PIRANHA, 4, "#h5bef90757cd445a3"},
    {UNIT_CORTEZ_SWORD, 4, "#hfb7896793be536de"}, {UNIT_POISON_POKEY, 4, "#ha3af3328cc0662fc"},
    {UNIT_X_YUX, 2, "#h6bcc43b0dfb6c19f"}, {UNIT_GLOOMTAIL, 4, "#he874aadf3ddc32b4"},
    {UNIT_BELDAM_CHAPTER8, 4, "#he0d4e8974d8dcd11"}, {UNIT_BOWSER_CHAPTER8, 4, "#h26e6511fee1d1c27"},
    {UNIT_SHADOW_QUEEN_PEACH, 4, "#h8a64f5893f81c100"}, {UNIT_SHADOW_QUEEN_DEMON, 4, "#h8a64f5893f81c100"},
    {UNIT_SHADOW_QUEEN_LEFT_RIGHT_HAND, 4, "#h8a64f5893f81c100"},
    {UNIT_SHADOW_QUEEN_DEAD_HANDS, 4, "#h8a64f5893f81c100"}, {UNIT_POISON_PUFF, 4, "#h5eeeca7052354c40"},
    {UNIT_BONETAIL, 1, "#h27a3628de89c4251"},
};
/* the chance that an enemy's hit wakes a sleeper: its first attack of each element */
static const KindKey kWakeEnemies[] = {
    {UNIT_GOOMBA, ELEMENT_NORMAL, "#h4e8f6d94678312ad"}, {UNIT_PARAGOOMBA, ELEMENT_NORMAL, "#hcb6c3ad50c31a31d"},
    {UNIT_SPIKY_GOOMBA, ELEMENT_NORMAL, "#hc9ee652aa4b52d32"}, {UNIT_SPINIA, ELEMENT_NORMAL, "#hb0b6e83affd3c8b1"},
    {UNIT_SPANIA, ELEMENT_NORMAL, "#hfb2ffc217da4db49"},
    {UNIT_LORD_CRUMP_PROLOGUE, ELEMENT_NORMAL, "#h10d4ee36658d83b0"},
    {UNIT_GUS, ELEMENT_NORMAL, "#h48e5f60072caa777"}, {UNIT_BLOOPER, ELEMENT_NORMAL, "#hb4b597fa6ffe08ff"},
    {UNIT_BLOOPER_LEFT_TENTACLE, ELEMENT_NORMAL, "#hef53104e09ae223a"},
    {UNIT_BLOOPER_RIGHT_TENTACLE, ELEMENT_NORMAL, "#h321ae53005debfc1"},
    {UNIT_KOOPATROL, ELEMENT_NORMAL, "#h3a70cc4f31487932"}, {UNIT_MAGIKOOPA, ELEMENT_NORMAL, "#h23858d1c72009915"},
    {UNIT_MAGIKOOPA_CLONE, ELEMENT_NORMAL, "#h23858d1c72009915"},
    {UNIT_KOOPA_TROOPA, ELEMENT_NORMAL, "#hf2d9244dddc466b2"},
    {UNIT_PARATROOPA, ELEMENT_NORMAL, "#hc0dac6c19a70e152"}, {UNIT_FUZZY, ELEMENT_NORMAL, "#h5b0fd3cc06c56c5b"},
    {UNIT_DULL_BONES, ELEMENT_NORMAL, "#h467d1c92dbce9531"}, {UNIT_BALD_CLEFT, ELEMENT_NORMAL, "#ha3ea119cf315281f"},
    {UNIT_BRISTLE, ELEMENT_NORMAL, "#h86f6911634abc5e1"}, {UNIT_GOLD_FUZZY, ELEMENT_NORMAL, "#h3418ea39e8197613"},
    {UNIT_FUZZY_HORDE, ELEMENT_NORMAL, "#h06585bb57bf848ce"}, {UNIT_RED_BONES, ELEMENT_NORMAL, "#hdbbc02bcfc7b2bb5"},
    {UNIT_HOOKTAIL, ELEMENT_NORMAL, "#h7fb78da26a26fe3d"}, {UNIT_HOOKTAIL, ELEMENT_FIRE, "#h361e3eacca7d61d5"},
    {UNIT_DARK_PUFF, ELEMENT_NORMAL, "#ha508c6bdd4160adf"}, {UNIT_DARK_PUFF, ELEMENT_ELECTRIC, "#h3174f616374a2064"},
    {UNIT_PALE_PIRANHA, ELEMENT_NORMAL, "#h07b99a54bcf9d448"}, {UNIT_CLEFT, ELEMENT_NORMAL, "#h640e2c63980dfeb7"},
    {UNIT_PIDER, ELEMENT_NORMAL, "#hbc8369aba3f7d367"}, {UNIT_X_NAUT, ELEMENT_NORMAL, "#h93917addf35e938b"},
    {UNIT_YUX, ELEMENT_NORMAL, "#h51cefabdad83350d"}, {UNIT_BELDAM_CHAPTER2, ELEMENT_ICE, "#hd477ddcbf1ea8e0f"},
    {UNIT_MARILYN_CHAPTER2, ELEMENT_NORMAL, "#hc64762e2ff2b7ac8"},
    {UNIT_VIVIAN_CHAPTER2, ELEMENT_NORMAL, "#h57a4a1661db8cae3"},
    {UNIT_VIVIAN_CHAPTER2, ELEMENT_FIRE, "#h4d0369c5c179f04b"}, {UNIT_MAGNUS, ELEMENT_NORMAL, "#h744b131b803cdaa4"},
    {UNIT_X_FIST, ELEMENT_NORMAL, "#h744b131b803cdaa4"},
    {UNIT_GOOMBA_GLITZVILLE, ELEMENT_NORMAL, "#h4e8f6d94678312ad"},
    {UNIT_KP_KOOPA, ELEMENT_NORMAL, "#h232b1801fcfc03b4"}, {UNIT_KP_PARATROOPA, ELEMENT_NORMAL, "#he07fca8f9c643bd4"},
    {UNIT_POKEY, ELEMENT_NORMAL, "#h688411d3b343dec4"}, {UNIT_LAKITU, ELEMENT_NORMAL, "#hc8c3b68f74e8f24f"},
    {UNIT_SPINY, ELEMENT_NORMAL, "#hc9675851fc09ab44"}, {UNIT_HYPER_BALD_CLEFT, ELEMENT_NORMAL, "#hea38eceff2ce8f1c"},
    {UNIT_BOB_OMB, ELEMENT_NORMAL, "#h6d10e6225191ae3e"}, {UNIT_BANDIT, ELEMENT_NORMAL, "#h771fd50385b938fd"},
    {UNIT_BIG_BANDIT, ELEMENT_NORMAL, "#h64fc21511b0d7ab3"},
    {UNIT_RED_SPIKY_BUZZY, ELEMENT_NORMAL, "#h8ac047ff30f0f7d9"},
    {UNIT_SHADY_KOOPA, ELEMENT_NORMAL, "#hfbc084a521f71c2c"},
    {UNIT_SHADY_PARATROOPA, ELEMENT_NORMAL, "#h082fb90d75d1614f"},
    {UNIT_RED_MAGIKOOPA, ELEMENT_NORMAL, "#h3d5588cb73aebf21"},
    {UNIT_RED_MAGIKOOPA_CLONE, ELEMENT_NORMAL, "#h3d5588cb73aebf21"},
    {UNIT_WHITE_MAGIKOOPA, ELEMENT_NORMAL, "#h26061f58279f677f"},
    {UNIT_WHITE_MAGIKOOPA_CLONE, ELEMENT_NORMAL, "#h26061f58279f677f"},
    {UNIT_GREEN_MAGIKOOPA, ELEMENT_NORMAL, "#hea4b903dfd5db201"},
    {UNIT_GREEN_MAGIKOOPA_CLONE, ELEMENT_NORMAL, "#hea4b903dfd5db201"},
    {UNIT_DARK_CRAW, ELEMENT_NORMAL, "#h59669c0dcc57c35d"}, {UNIT_HAMMER_BRO, ELEMENT_NORMAL, "#hf71fba027a03cddb"},
    {UNIT_BOOMERANG_BRO, ELEMENT_NORMAL, "#ha814873a4ebb0277"}, {UNIT_FIRE_BRO, ELEMENT_FIRE, "#h8816fa67f4915be5"},
    {UNIT_RED_CHOMP, ELEMENT_NORMAL, "#h8923a3e2b07ba517"},
    {UNIT_DARK_KOOPATROL, ELEMENT_NORMAL, "#h57ef27f832549bba"},
    {UNIT_IRON_CLEFT_RED, ELEMENT_NORMAL, "#h79a1c0020b685c12"},
    {UNIT_IRON_CLEFT_GREEN, ELEMENT_NORMAL, "#h79a1c0020b685c12"},
    {UNIT_BOWSER_CHAPTER3, ELEMENT_NORMAL, "#h16a3f8e7933c01e0"},
    {UNIT_BOWSER_CHAPTER3, ELEMENT_FIRE, "#h4598b6efa6c1463f"},
    {UNIT_RAWK_HAWK, ELEMENT_NORMAL, "#hf9a23f76022706e2"}, {UNIT_MACHO_GRUBBA, ELEMENT_NORMAL, "#h76a35a6528f71226"},
    {UNIT_HYPER_GOOMBA, ELEMENT_NORMAL, "#he19932be6d4afe7e"},
    {UNIT_HYPER_PARAGOOMBA, ELEMENT_NORMAL, "#h7266abc39a1a4c54"},
    {UNIT_HYPER_SPIKY_GOOMBA, ELEMENT_NORMAL, "#ha04e44f60a6d03eb"},
    {UNIT_CRAZEE_DAYZEE, ELEMENT_NORMAL, "#had1c11ad6dfc5d09"},
    {UNIT_AMAZY_DAYZEE, ELEMENT_NORMAL, "#hfc7494ac98144dbd"},
    {UNIT_HYPER_CLEFT, ELEMENT_NORMAL, "#h642db2dbda82a654"},
    {UNIT_BUZZY_BEETLE, ELEMENT_NORMAL, "#h5da41dd2c3d08226"}, {UNIT_SPIKE_TOP, ELEMENT_NORMAL, "#h548e3ff4d66be6af"},
    {UNIT_SWOOPER, ELEMENT_NORMAL, "#hfbad81777b73e74a"}, {UNIT_BOO, ELEMENT_NORMAL, "#h10663b08556c32d4"},
    {UNIT_ATOMIC_BOO, ELEMENT_NORMAL, "#h7f3048005d147c4e"},
    {UNIT_DOOPLISS_CHAPTER4_FIGHT1, ELEMENT_NORMAL, "#hd5e5ff83e2d49af9"},
    {UNIT_DOOPLISS_CHAPTER4_INVINCIBLE, ELEMENT_NORMAL, "#hea9d1b9c1c6ab060"},
    {UNIT_DOOPLISS_CHAPTER4_FIGHT2, ELEMENT_NORMAL, "#h8688105574eb9989"},
    {UNIT_GOOMBELLA_CHAPTER4, ELEMENT_NORMAL, "#hd7d64cee0a4a6308"},
    {UNIT_KOOPS_CHAPTER4, ELEMENT_NORMAL, "#h543ca3994a292bae"},
    {UNIT_YOSHI_CHAPTER4, ELEMENT_NORMAL, "#hac716b6cf09f5910"},
    {UNIT_FLURRIE_CHAPTER4, ELEMENT_NORMAL, "#h9ffa526698de6ef5"}, {UNIT_EMBER, ELEMENT_FIRE, "#h4990fe334337b132"},
    {UNIT_LAVA_BUBBLE, ELEMENT_FIRE, "#he1ca375cc8564d54"}, {UNIT_GREEN_FUZZY, ELEMENT_NORMAL, "#h5520a35678b69f07"},
    {UNIT_FLOWER_FUZZY, ELEMENT_NORMAL, "#h1b53e332113a5522"},
    {UNIT_PUTRID_PIRANHA, ELEMENT_NORMAL, "#heb6a1a2d0d35f249"},
    {UNIT_PARABUZZY, ELEMENT_NORMAL, "#h2bedd2598164d3a2"}, {UNIT_BULLET_BILL, ELEMENT_NORMAL, "#h6a806ddbb39b5c7c"},
    {UNIT_BULKY_BOB_OMB, ELEMENT_EXPLOSION, "#h568ac94b3576a43a"},
    {UNIT_CORTEZ, ELEMENT_NORMAL, "#h4dc29c7708bddc4b"}, {UNIT_CORTEZ_SWORD, ELEMENT_NORMAL, "#hfb7896793be536de"},
    {UNIT_CORTEZ_HOOK, ELEMENT_NORMAL, "#h381d8ee75ecbbfd4"},
    {UNIT_CORTEZ_RAPIER, ELEMENT_NORMAL, "#h6da49ce9af0daa36"},
    {UNIT_CORTEZ_SABER, ELEMENT_NORMAL, "#h167b1f44d6e87766"},
    {UNIT_LORD_CRUMP_CHAPTER5, ELEMENT_NORMAL, "#hb2a3bc3cf3f061de"},
    {UNIT_X_NAUTS_CRUMP_FORMATION1, ELEMENT_NORMAL, "#hc7413801289395f6"},
    {UNIT_X_NAUTS_CRUMP_FORMATION2, ELEMENT_NORMAL, "#h5a68aece7200d10d"},
    {UNIT_X_NAUTS_CRUMP_FORMATION3, ELEMENT_NORMAL, "#hd70637b52998f368"},
    {UNIT_RUFF_PUFF, ELEMENT_NORMAL, "#h7e8d060fc04f3d67"}, {UNIT_RUFF_PUFF, ELEMENT_ELECTRIC, "#h8a6b0403da8f0c3c"},
    {UNIT_POISON_POKEY, ELEMENT_NORMAL, "#ha3af3328cc0662fc"},
    {UNIT_SPIKY_PARABUZZY, ELEMENT_NORMAL, "#h083d03d3f31fdfab"},
    {UNIT_DARK_BOO, ELEMENT_NORMAL, "#hce220c9652b282a3"}, {UNIT_SMORG, ELEMENT_NORMAL, "#h85686f977a16be04"},
    {UNIT_SMORG_MIASMA_TENTACLE_A, ELEMENT_NORMAL, "#he7a7776072fa4d14"},
    {UNIT_SMORG_MIASMA_TENTACLE_B, ELEMENT_NORMAL, "#he7a7776072fa4d14"},
    {UNIT_SMORG_MIASMA_TENTACLE_C, ELEMENT_NORMAL, "#he7a7776072fa4d14"},
    {UNIT_SMORG_MIASMA_CLAW, ELEMENT_NORMAL, "#hc5460a7c4b266def"},
    {UNIT_ICE_PUFF, ELEMENT_NORMAL, "#h9200ebe2a8a4fb3c"}, {UNIT_ICE_PUFF, ELEMENT_ICE, "#h2d0da25799a0d447"},
    {UNIT_FROST_PIRANHA, ELEMENT_NORMAL, "#h5fcfa75a1cc8b368"},
    {UNIT_MOON_CLEFT, ELEMENT_NORMAL, "#h7ea7611018a2925f"}, {UNIT_Z_YUX, ELEMENT_NORMAL, "#h4945eda97112c42e"},
    {UNIT_X_YUX, ELEMENT_NORMAL, "#h6bcc43b0dfb6c19f"}, {UNIT_X_NAUT_PHD, ELEMENT_FIRE, "#h6449cda55eecf470"},
    {UNIT_X_NAUT_PHD, ELEMENT_NORMAL, "#he25f4de856b37f3a"},
    {UNIT_ELITE_X_NAUT, ELEMENT_NORMAL, "#h371def3ceefda313"}, {UNIT_MAGNUS2_0, ELEMENT_NORMAL, "#hb27fadd116bcaa86"},
    {UNIT_X_PUNCH, ELEMENT_NORMAL, "#hb27fadd116bcaa86"}, {UNIT_SWOOPULA, ELEMENT_NORMAL, "#h6393fe95cede7029"},
    {UNIT_PHANTOM_EMBER, ELEMENT_FIRE, "#h61f8a2ab8c6a4317"},
    {UNIT_BOMBSHELL_BILL, ELEMENT_NORMAL, "#hf950c6cfccea5c90"},
    {UNIT_CHAIN_CHOMP, ELEMENT_NORMAL, "#hca5107199223f972"},
    {UNIT_DARK_WIZZERD, ELEMENT_NORMAL, "#hd273714a1a73b34f"},
    {UNIT_DARK_WIZZERD, ELEMENT_ELECTRIC, "#h34cc228b6dba3687"},
    {UNIT_DARK_WIZZERD_CLONE, ELEMENT_NORMAL, "#hd273714a1a73b34f"},
    {UNIT_DARK_WIZZERD_CLONE, ELEMENT_ELECTRIC, "#h34cc228b6dba3687"},
    {UNIT_DRY_BONES, ELEMENT_NORMAL, "#h775a39638bc90791"}, {UNIT_DARK_BONES, ELEMENT_NORMAL, "#ha5a0c4824ecde7a5"},
    {UNIT_GLOOMTAIL, ELEMENT_NORMAL, "#h607698a8c8e79b54"}, {UNIT_BELDAM_CHAPTER8, ELEMENT_ICE, "#hd477d8cbf1ea8590"},
    {UNIT_MARILYN_CHAPTER8, ELEMENT_NORMAL, "#hc64767e2ff2b8347"},
    {UNIT_DOOPLISS_CHAPTER8, ELEMENT_NORMAL, "#h0c5bf5cfd5a9f280"},
    {UNIT_DOOPLISS_CHAPTER8, ELEMENT_EXPLOSION, "#hc381b353813bbc76"},
    {UNIT_BOWSER_CHAPTER8, ELEMENT_NORMAL, "#hd1a52ef90948a1d2"},
    {UNIT_BOWSER_CHAPTER8, ELEMENT_FIRE, "#hb370c0c183814215"},
    {UNIT_KAMMY_KOOPA, ELEMENT_NORMAL, "#h0d01dfe7e24198e3"}, {UNIT_GRODUS, ELEMENT_ELECTRIC, "#ha21875ee1182ffc0"},
    {UNIT_GRODUS, ELEMENT_FIRE, "#hfeeedcf04aef670e"}, {UNIT_GRODUS, ELEMENT_ICE, "#hb5319e52c536b631"},
    {UNIT_GRODUS_X, ELEMENT_NORMAL, "#h9171464233e68676"},
    {UNIT_SHADOW_QUEEN_PEACH, ELEMENT_ELECTRIC, "#hdcaf8277ac0df45c"},
    {UNIT_SHADOW_QUEEN_PEACH, ELEMENT_NORMAL, "#h7bfb8f63397d4810"},
    {UNIT_SHADOW_QUEEN_DEMON, ELEMENT_ELECTRIC, "#hdcaf8277ac0df45c"},
    {UNIT_SHADOW_QUEEN_DEMON, ELEMENT_NORMAL, "#h7bfb8f63397d4810"},
    {UNIT_SHADOW_QUEEN_LEFT_RIGHT_HAND, ELEMENT_ELECTRIC, "#hdcaf8277ac0df45c"},
    {UNIT_SHADOW_QUEEN_LEFT_RIGHT_HAND, ELEMENT_NORMAL, "#h7bfb8f63397d4810"},
    {UNIT_SHADOW_QUEEN_DEAD_HANDS, ELEMENT_ELECTRIC, "#hdcaf8277ac0df45c"},
    {UNIT_SHADOW_QUEEN_DEAD_HANDS, ELEMENT_NORMAL, "#h7bfb8f63397d4810"},
    {UNIT_GLOOMBA, ELEMENT_NORMAL, "#h8558a18211c54342"}, {UNIT_PARAGLOOMBA, ELEMENT_NORMAL, "#h2d8067772c622388"},
    {UNIT_SPIKY_GLOOMBA, ELEMENT_NORMAL, "#h0ff069d08f1bf627"},
    {UNIT_DARK_KOOPA, ELEMENT_NORMAL, "#hc1b2f7041a6d5e34"},
    {UNIT_DARK_PARATROOPA, ELEMENT_NORMAL, "#h5f528d434c20fe77"},
    {UNIT_BADGE_BANDIT, ELEMENT_NORMAL, "#h2429f77f4562332d"},
    {UNIT_DARK_LAKITU, ELEMENT_NORMAL, "#h60d56b8a26c666d6"},
    {UNIT_SKY_BLUE_SPINY, ELEMENT_NORMAL, "#hb76e89c781f78fdd"}, {UNIT_WIZZERD, ELEMENT_NORMAL, "#h1d9c46535736bf53"},
    {UNIT_WIZZERD, ELEMENT_ELECTRIC, "#h754f81ad00a8b913"},
    {UNIT_PIRANHA_PLANT, ELEMENT_NORMAL, "#hb03f6e4e915796c8"}, {UNIT_SPUNIA, ELEMENT_NORMAL, "#h7adcac4169ab3e5d"},
    {UNIT_ARANTULA, ELEMENT_NORMAL, "#h6f3270273c79e4e5"}, {UNIT_DARK_BRISTLE, ELEMENT_NORMAL, "#h7a3747baa7030c99"},
    {UNIT_POISON_PUFF, ELEMENT_NORMAL, "#h0ed7ede9392c759e"}, {UNIT_SWAMPIRE, ELEMENT_NORMAL, "#h22a520ec57fd0ac5"},
    {UNIT_BOB_ULK, ELEMENT_EXPLOSION, "#h8215ee51b2c6a64c"},
    {UNIT_ELITE_WIZZERD, ELEMENT_NORMAL, "#hc75c4637177d88a9"},
    {UNIT_ELITE_WIZZERD, ELEMENT_ELECTRIC, "#h3dafe97dc3bbd375"},
    {UNIT_ELITE_WIZZERD_CLONE, ELEMENT_NORMAL, "#hc75c4637177d88a9"},
    {UNIT_ELITE_WIZZERD_CLONE, ELEMENT_ELECTRIC, "#h3dafe97dc3bbd375"},
    {UNIT_BONETAIL, ELEMENT_NORMAL, "#h0458289b9ca093d2"},
};
extern BattleWeapon ItemWeaponData_FirstLovePuddingSleep, ItemWeaponData_FirstLovePuddingTrans;
extern BattleWeapon ItemWeaponData_PeachTaltDodge, ItemWeaponData_PeachTaltSleep;
/* the items' weapons */
static const struct {
    const BattleWeapon* weapon;
    const char* key;
} kWakeItems[] = {
    {&ItemWeaponData_Attiike_Shisshi, "#h119245b7e47aa069"}, {&ItemWeaponData_BiribiriCandy, "#h7daf4b8b72b6a292"},
    {&ItemWeaponData_Biribiri_Kinoko, "#h69af0da160525fe4"}, {&ItemWeaponData_BomberEgg, "#hdb1b5b81e5540039"},
    {&ItemWeaponData_CoconutsBomb, "#h84d5129d6fd65f81"}, {&ItemWeaponData_CookingItem, "#hf1453df8eefc2e56"},
    {&ItemWeaponData_Dekadeka_Drink, "#h9fdea2f3892e9bad"}, {&ItemWeaponData_Fire_Flower, "#h117f4f4451e0bf7e"},
    {&ItemWeaponData_FirstLovePuddingBiribiri, "#h30a2958cdbc93afe"},
    {&ItemWeaponData_FirstLovePuddingSleep, "#h0f575ae43ad284f9"},
    {&ItemWeaponData_FirstLovePuddingTrans, "#hc10dcf3b05272648"}, {&ItemWeaponData_FreshJuice, "#hbc3e23f19c3f1baf"},
    {&ItemWeaponData_Funyafunya_Kun, "#hecb8ed202608dbc7"}, {&ItemWeaponData_FutarideForever, "#ha21fcf64304d6b10"},
    {&ItemWeaponData_Guruguru_Memawashi, "#hea13ec54a46b0731"}, {&ItemWeaponData_HealthySalad, "#h1f0c2294a73feb9b"},
    {&ItemWeaponData_Honey_Syrup, "#h3b277b4f41f0c0c7"}, {&ItemWeaponData_IceCandy, "#h236042b7309be4cd"},
    {&ItemWeaponData_Irekaeeru, "#h1a314cce4a157059"}, {&ItemWeaponData_Jiwajiwa_Kinoko, "#hfaec53f38438be5c"},
    {&ItemWeaponData_Jiwajiwa_Syrup, "#h860cbd0823ded3c0"}, {&ItemWeaponData_KachikachiDish, "#hab77f738cc455589"},
    {&ItemWeaponData_Kaminari_Dokkan, "#h00aea3c359c71cab"},
    {&ItemWeaponData_Kaminari_Gorogoro, "#hcd54dd7db1159a93"}, {&ItemWeaponData_KararinaPasta, "#hb6a327e597461dd1"},
    {&ItemWeaponData_Katikati_Koura, "#he9ee644c73f7d5cb"}, {&ItemWeaponData_Kinkyuu_Kinoko, "#h56b9a419e43630c8"},
    {&ItemWeaponData_Kinoko, "#h6eadfb8cf4d1e865"}, {&ItemWeaponData_Kirakira_Otoshi, "#he3505aa6bb3c0177"},
    {&ItemWeaponData_Koorino_Ibuki, "#h44de7bbbdbe8ffb0"}, {&ItemWeaponData_LastDinner, "#h2cd2572fe2a43f81"},
    {&ItemWeaponData_Madowaseno_Kona, "#had0ec79a30673e16"}, {&ItemWeaponData_Maple_Syrup, "#h7ebd90bdbadb939d"},
    {&ItemWeaponData_MeromeroCake, "#hcb004c4317a43ed9"}, {&ItemWeaponData_Minimini_Kun, "#h86c3f139718a68a5"},
    {&ItemWeaponData_NancyDynamite, "#h4bcc334fb1e7cb35"}, {&ItemWeaponData_NancyFrappe, "#h8abbb43eb2dda818"},
    {&ItemWeaponData_Naniga_Okorukana, "#hb06065627a1acdc4"}, {&ItemWeaponData_Nemure_Yoikoyo, "#h7102c28e2866c198"},
    {&ItemWeaponData_PeachTaltBiribiri, "#h1002895ac720f965"}, {&ItemWeaponData_PeachTaltDodge, "#h522ac1b8cdb6ade8"},
    {&ItemWeaponData_PeachTaltSleep, "#h9df302fc2482a2c0"}, {&ItemWeaponData_PoisonKinoko, "#h7d4557ae5377495c"},
    {&ItemWeaponData_Pow_Block, "#h00069b4ddb13b708"}, {&ItemWeaponData_RedKararing, "#hef665c68b0f1cf37"},
    {&ItemWeaponData_Royal_Jelly, "#h7610d0499900fa88"}, {&ItemWeaponData_Shikaeshino_Kona, "#h86b3c511badd6a00"},
    {&ItemWeaponData_Sinabita_Kinoko, "#ha5db7ef4f3029a2d"}, {&ItemWeaponData_SnowRabbit, "#h7d5c71c91103ed60"},
    {&ItemWeaponData_SpaceFood, "#hf323dcecad1d6fff"}, {&ItemWeaponData_StarryDinner, "#h9a1c75c3cb2bc48a"},
    {&ItemWeaponData_Stop_Watch, "#h15ac02de303ec5ec"}, {&ItemWeaponData_Suitooru, "#hca29d18b3dae1412"},
    {&ItemWeaponData_Sukkiri_Drink, "#hc28407bbec17fc0d"}, {&ItemWeaponData_Super_Kinoko, "#hb28ea2f6aae9fd41"},
    {&ItemWeaponData_Tankobu, "#hb2864d5db7ee269c"}, {&ItemWeaponData_TeaKinoko, "#h24a2c59d94a7053e"},
    {&ItemWeaponData_Teki_Yokeeru, "#h6b8a37033320af2e"}, {&ItemWeaponData_Teresano_Fuku, "#he0f457c641bd0e37"},
    {&ItemWeaponData_Ultra_Kinoko, "#h19087d8ecc42f75a"}, {&ItemWeaponData_Yurayura_Jishin, "#h5754315c861e4e60"},
};
/* the audience's can, rock, bone and hammer; then the stage's: the iron frame by rank, what falls by rank and kind, the
 * nozzles by type, the scenery by whom it hits (all, Mario's side, the enemies) */
static const char* const kWakeOthers[PORT_WAKE_OTHERS] = {
    "#hbe0cf58ebc605002", "#hfb89b3b94c8ef458", "#h4e32147b9991d391", "#h6122632a549295b9", "#h761888293f5723cb",
    "#h761889293f57257e", "#h76188a293f572731", "#h76188b293f5728e4", "#h05173ef6c23f0c4a", "#haf53ed6f9cc01995",
    "#h8af508b76b764e58", "#h37dbb3052b191323", "#h3d772786b243745e", "#h407f75dc4e54a129", "#hd879f7e0a9e5fa8c",
    "#h0cf237489a403077", "#ha8371576611ee6e2", "#h05173df6c23f0a97", "#haf53ea6f9cc0147c", "#h8af50bb76b765371",
    "#h37dbb4052b1914d6", "#h3d772686b24372ab", "#h407f72dc4e549c10", "#hd879fae0a9e5ffa5", "#h0cf238489a40322a",
    "#ha8371476611ee52f", "#h05173cf6c23f08e4", "#haf53eb6f9cc0162f", "#h8af50ab76b7651be", "#h37dbb5052b191689",
    "#h3d772586b24370f8", "#h407f73dc4e549dc3", "#hd879f9e0a9e5fdf2", "#h0cf239489a4033dd", "#ha8371376611ee37c",
    "#h05173bf6c23f0731", "#haf53e86f9cc01116", "#h8af50db76b7656d7", "#h37dbb6052b19183c", "#h3d772c86b2437cdd",
    "#h407f78dc4e54a642", "#hd879f4e0a9e5f573", "#h0cf232489a4027f8", "#ha8371276611ee1c9", "#hb14e30658bf8672e",
    "#h73587964d5dbf782", "#hc4ad82067061cdb7", "#hb8108f4e52661adf", "#h04d89c3dbc3b9a9c", "#h8383058a478bb121",
    "#h0db982ae2df73413",
};
/* the moves of Mario and his partners, by their weapons: what each earns in Star Power. An own fighter's that isn't
 * here (a guest's from another game) counts as the first of the partners', STAR_PARTNER */
extern BattleWeapon marioDefaultWeapon_Jump;
extern BattleWeapon marioWeapon_KururinJump;
extern BattleWeapon marioWeapon_KururinJump2;
extern BattleWeapon marioWeapon_JyabaraJump;
extern BattleWeapon marioWeapon_JyabaraJumpFailed;
extern BattleWeapon marioDefaultWeapon_FirstAttackKaitenHammer;
extern BattleWeapon marioDefaultWeapon_FirstAttackUltraHammer;
extern BattleWeapon marioDefaultWeapon_Hammer;
extern BattleWeapon marioWeapon_KaitenHammer;
extern BattleWeapon marioWeapon_UltraHammer;
extern BattleWeapon marioWeapon_UltraHammerFinish;
extern BattleWeapon badgeWeapon_TugitugiJump;
extern BattleWeapon badgeWeapon_GatsunJump;
extern BattleWeapon badgeWeapon_RenzokuJump;
extern BattleWeapon badgeWeapon_TatsumakiJump;
extern BattleWeapon badgeWeapon_MiniminiFumi;
extern BattleWeapon badgeWeapon_NemuraseFumi;
extern BattleWeapon badgeWeapon_FunyafunyaJump;
extern BattleWeapon badgeWeapon_GatsunHammer;
extern BattleWeapon badgeWeapon_JishinHammer;
extern BattleWeapon badgeWeapon_HammerNageru;
extern BattleWeapon badgeWeapon_TsuranukiNaguri;
extern BattleWeapon badgeWeapon_ConfuseHammer;
extern BattleWeapon badgeWeapon_FireNaguri;
extern BattleWeapon badgeWeapon_FireNaguriFailed;
extern BattleWeapon badgeWeapon_IceNaguri;
extern BattleWeapon marioWeapon_BakuGame;
extern BattleWeapon marioWeapon_Scissor;
extern BattleWeapon marioWeapon_ZubaStar;
extern BattleWeapon marioWeapon_Genki0;
extern BattleWeapon marioWeapon_Genki1;
extern BattleWeapon marioWeapon_Deka;
extern BattleWeapon marioWeapon_Muki;
extern BattleWeapon marioWeapon_Suki;
extern BattleWeapon partyWeapon_ChristineNormalAttack;
extern BattleWeapon partyWeapon_ChristineMonosiri;
extern BattleWeapon partyWeapon_ChristineRenzokuAttack;
extern BattleWeapon partyWeapon_ChristineKiss;
extern BattleWeapon partyWeapon_NokotarouFirstAttack;
extern BattleWeapon partyWeapon_NokotarouKouraAttack;
extern BattleWeapon partyWeapon_NokotarouSyubibinKoura;
extern BattleWeapon partyWeapon_NokotarouKouraGuard;
extern BattleWeapon partyWeapon_NokotarouTsuranukiKoura;
extern BattleWeapon partyWeapon_ClaudaNormalAttack;
extern BattleWeapon partyWeapon_ClaudaBreathAttack;
extern BattleWeapon partyWeapon_ClaudaPredationAttack;
extern BattleWeapon partyWeapon_ClaudaKumogakureAttack;
extern BattleWeapon partyWeapon_YoshiNormalAttack;
extern BattleWeapon partyWeapon_YoshiNomikomi_Spew;
extern BattleWeapon partyWeapon_YoshiNomikomi_Shot;
extern BattleWeapon partyWeapon_YoshiNomikomi_Dmg0;
extern BattleWeapon partyWeapon_YoshiNomikomi_Fire;
extern BattleWeapon partyWeapon_YoshiEggAttack_Minimini;
extern BattleWeapon partyWeapon_YoshiCallGuard;
extern BattleWeapon partyWeapon_VivianNormalAttack;
extern BattleWeapon partyWeapon_VivianShadowGuard;
extern BattleWeapon partyWeapon_VivianMagicalPowder;
extern BattleWeapon partyWeapon_VivianCharmKissAttack;
extern BattleWeapon partyWeapon_SandersFirstAttack;
extern BattleWeapon partyWeapon_SandersNormalAttack;
extern BattleWeapon partyWeapon_SandersTimeBombSet;
extern BattleWeapon partyWeapon_SandersCounterSet;
extern BattleWeapon partyWeapon_SandersSuperBombAttack;
extern BattleWeapon partyWeapon_ChuchurinaNormalAttackLeft;
extern BattleWeapon partyWeapon_ChuchurinaNormalAttackRight;
extern BattleWeapon partyWeapon_ChuchurinaNormalAttackLeftLast;
extern BattleWeapon partyWeapon_ChuchurinaNormalAttackRightLast;
extern BattleWeapon partyWeapon_ChuchurinaMadowaseAttack;
extern BattleWeapon partyWeapon_ChuchurinaItemSteal;
extern BattleWeapon partyWeapon_ChuchurinaKiss;
static const struct {
    const BattleWeapon* weapon;
    const char* key;
} kStarMoves[] = {
    {&marioDefaultWeapon_Jump, "#h5a1cdf8f179f5e6b"},
    {&marioWeapon_KururinJump, "#h5f181dd52de5e6aa"},
    {&marioWeapon_KururinJump2, "#h27dff6a303878a67"},
    {&marioWeapon_JyabaraJump, "#h983de766b0853880"},
    {&marioWeapon_JyabaraJumpFailed, "#hce035a306520745c"},
    {&marioDefaultWeapon_FirstAttackKaitenHammer, "#h38d251af2dcf481b"},
    {&marioDefaultWeapon_FirstAttackUltraHammer, "#hdf69ca106a9bea2b"},
    {&marioDefaultWeapon_Hammer, "#hc45c61c2fdc1be7d"},
    {&marioWeapon_KaitenHammer, "#hc6f2fb83ccf2e35e"},
    {&marioWeapon_UltraHammer, "#hbb67dc56d23c2898"},
    {&marioWeapon_UltraHammerFinish, "#h888bf952209fed32"},
    {&badgeWeapon_TugitugiJump, "#hf0a75699bba087c6"},
    {&badgeWeapon_GatsunJump, "#h33067bddb2acf6d8"},
    {&badgeWeapon_RenzokuJump, "#hf49081b9351a1bfe"},
    {&badgeWeapon_TatsumakiJump, "#hc6bc6f55267b731d"},
    {&badgeWeapon_MiniminiFumi, "#h61c8ed16c16d1b8d"},
    {&badgeWeapon_NemuraseFumi, "#h195a72095282733b"},
    {&badgeWeapon_FunyafunyaJump, "#hc8e657906de688dc"},
    {&badgeWeapon_GatsunHammer, "#h15279f21af197452"},
    {&badgeWeapon_JishinHammer, "#h7333bb88c9ecf473"},
    {&badgeWeapon_HammerNageru, "#hd96f914bbc0b94c0"},
    {&badgeWeapon_TsuranukiNaguri, "#hf8423388b3b321c8"},
    {&badgeWeapon_ConfuseHammer, "#h121ec82c86bdd741"},
    {&badgeWeapon_FireNaguri, "#h279e1cc2bde8b11a"},
    {&badgeWeapon_FireNaguriFailed, "#haa37be21f7b3d44a"},
    {&badgeWeapon_IceNaguri, "#hd4e5917357a4921d"},
    {&marioWeapon_BakuGame, "#h4dbce03644a57e3a"},
    {&marioWeapon_Scissor, "#hb4a339ed539214f9"},
    {&marioWeapon_ZubaStar, "#h8eacde4d6bf3d7f1"},
    {&marioWeapon_Genki0, "#h7160eb6e74ebb7b3"},
    {&marioWeapon_Genki1, "#h7160ea6e74ebb600"},
    {&marioWeapon_Deka, "#h455237c2d5d61936"},
    {&marioWeapon_Muki, "#h96237f7a9a3be51f"},
    {&marioWeapon_Suki, "#heba3f071a393a191"},
    {&partyWeapon_ChristineNormalAttack, "#he7ac9c5171fdd0d9"},
    {&partyWeapon_ChristineMonosiri, "#hf04b64be37bc31b9"},
    {&partyWeapon_ChristineRenzokuAttack, "#haafab7806e13db97"},
    {&partyWeapon_ChristineKiss, "#h0f75cd7d9f7a24b1"},
    {&partyWeapon_NokotarouFirstAttack, "#hbd1366cbca76cd52"},
    {&partyWeapon_NokotarouKouraAttack, "#h5e1868ac2edc3df3"},
    {&partyWeapon_NokotarouSyubibinKoura, "#hfd00d8eb6690f19d"},
    {&partyWeapon_NokotarouKouraGuard, "#hd061b1e32bcf62fb"},
    {&partyWeapon_NokotarouTsuranukiKoura, "#hd498e57bf6206bf3"},
    {&partyWeapon_ClaudaNormalAttack, "#h59173b212f4973fa"},
    {&partyWeapon_ClaudaBreathAttack, "#hce5ed14b4510778a"},
    {&partyWeapon_ClaudaPredationAttack, "#hce5ed04b451075d7"},
    {&partyWeapon_ClaudaKumogakureAttack, "#hc89ab137f80ef421"},
    {&partyWeapon_YoshiNormalAttack, "#h02fd3135a0de09f3"},
    {&partyWeapon_YoshiNomikomi_Spew, "#hc81884c1a84769d5"},
    {&partyWeapon_YoshiNomikomi_Shot, "#h999a9dc21f6778b6"},
    {&partyWeapon_YoshiNomikomi_Dmg0, "#h68019d3095a5463e"},
    {&partyWeapon_YoshiNomikomi_Fire, "#h4a647a1ffc982282"},
    {&partyWeapon_YoshiEggAttack_Minimini, "#hc81a59f7c8130869"},
    {&partyWeapon_YoshiCallGuard, "#h31efaa7ba1ec0f6f"},
    {&partyWeapon_VivianNormalAttack, "#h69cc3d442f014e55"},
    {&partyWeapon_VivianShadowGuard, "#h3007aa830c579b4b"},
    {&partyWeapon_VivianMagicalPowder, "#h3007ab830c579cfe"},
    {&partyWeapon_VivianCharmKissAttack, "#h3007ac830c579eb1"},
    {&partyWeapon_SandersFirstAttack, "#h67bb739d85ccda63"},
    {&partyWeapon_SandersNormalAttack, "#h1b9311107b80bf50"},
    {&partyWeapon_SandersTimeBombSet, "#haa5940be7b0d60fc"},
    {&partyWeapon_SandersCounterSet, "#haa5943be7b0d6615"},
    {&partyWeapon_SandersSuperBombAttack, "#haa5942be7b0d6462"},
    {&partyWeapon_ChuchurinaNormalAttackLeft, "#he4ccb1d73708567f"},
    {&partyWeapon_ChuchurinaNormalAttackRight, "#he4ccc7d737087be1"},
    {&partyWeapon_ChuchurinaNormalAttackLeftLast, "#h07d6f53136d09630"},
    {&partyWeapon_ChuchurinaNormalAttackRightLast, "#hf6238701a4e41b7e"},
    {&partyWeapon_ChuchurinaMadowaseAttack, "#h248dc944d44d8628"},
    {&partyWeapon_ChuchurinaItemSteal, "#h8435c9aebccae276"},
    {&partyWeapon_ChuchurinaKiss, "#hcc2f6774ef2699f9"},
};
#define STAR_PARTNER 34 /* kStarMoves' first partner's move */
/* the badges (and the three Gold Bars) whose prices a linked remake has: our item, its name there */
static const struct {
    short item;
    const char* key;
} kPriced[] = {
    {127, "#h075712fec5c7e566"}, {240, "#hedc96802306a9b1a"}, {241, "#hafdf62007afb5cdc"},
    {242, "#h7a366d08fabbdd6c"}, {243, "#h6679a08ac32c822f"}, {244, "#hc73cdd53ce11ddc3"},
    {245, "#h049e184a522ed95d"}, {246, "#hfb8c756650fb6802"}, {247, "#h10d27152b4790ed2"},
    {248, "#h9676e917629bc5f5"}, {249, "#h94c7ef815d494ce2"}, {250, "#hef645c6bb6f5ddea"},
    {251, "#h1b83921524f14d57"}, {252, "#h2a9a4b6261289d68"}, {253, "#h0f5f5f4e85906153"},
    {254, "#hb2ae8a1d6939b850"}, {255, "#h9e29af7778913f77"}, {256, "#h1449422d4ef0ec5f"},
    {257, "#h7bccb4231dda53f0"}, {258, "#h6ff81ee73a5e05c0"}, {259, "#hb70d1a85c3496b67"},
    {260, "#h6858514a7f2dff5d"}, {261, "#hf96fae1025804bc2"}, {262, "#h63f30aca6d32d1f4"},
    {263, "#h4e9e65a5306486f3"}, {264, "#ha921a0691e63a44a"}, {266, "#he8c4d8ed939e9705"},
    {267, "#h7c183b2f734eb9da"}, {268, "#h886ab7f289c0b02c"}, {269, "#hc1bf3b7f4d37e9db"},
    {270, "#h2e52716073a2baf6"}, {271, "#h6ed83c4145e64801"}, {272, "#h7b36fd2189266115"},
    {273, "#he7280548c1fe846a"}, {274, "#hec1048cd8498c6c9"}, {275, "#h03a682af41ba7e76"},
    {276, "#h9428456112fc242a"}, {277, "#hde9fc459e79f442d"}, {278, "#h12959e6485362d4b"},
    {279, "#hff6432a4b9cd6c44"}, {280, "#h69a497be25573632"}, {281, "#h26ef911caca64dac"},
    {282, "#hf92ba5fbb9a6a35b"}, {283, "#he56efb077c60e7b5"}, {284, "#h6627c3442359cee3"},
    {285, "#hbff4b0ad7d54b944"}, {286, "#h0546ae94a4ea44c3"}, {287, "#h833b16ab5c6bded7"},
    {288, "#h2ef99be1e0188cdf"}, {289, "#hcc0bd0617f97b616"}, {290, "#h32709687f328deb0"},
    {291, "#h5f793a30ef08a454"}, {292, "#hd5a60602359d2e5c"}, {293, "#ha54db91f51ff590b"},
    {294, "#hb15b7c63d8459f9f"}, {295, "#h24ed1872ff1fec9d"}, {296, "#hd6287ce404917902"},
    {297, "#h4198bcf52cb46cd8"}, {299, "#h30f8900c9798cb56"}, {300, "#ha1a3d1a259932de1"},
    {301, "#h9ae4e253f2abd14d"}, {302, "#h7083f0f7da0bc372"}, {303, "#h80a0c22ef6f4b94a"},
    {305, "#h5839b63e49640783"}, {306, "#h4e9b2bb60299a6b4"}, {308, "#heaa1b31a0118bae3"},
    {309, "#h1f51598f3f086808"}, {310, "#h065556eebd422894"}, {311, "#hcaef9a69ff080824"},
    {312, "#head043e20d33c7ff"}, {313, "#had6876a93879019a"}, {314, "#h653f30f28cc1095f"},
    {315, "#h98a18286f7dfa7cc"}, {316, "#h98a19286f7dfc2fc"}, {317, "#h98a18f86f7dfbde3"},
    {318, "#h98a18d86f7dfba7d"}, {319, "#h98a18486f7dfab32"}, {320, "#ha6c3dbfe02d9ecea"},
    {321, "#hebdd40072fa2169d"}, {322, "#h8219dba3650db658"}, {323, "#hc577dde265f5276d"},
    {324, "#h4dde421bf9f465aa"}, {325, "#hab1476dfbdb2c456"}, {326, "#h1a13c753ed701f6c"},
    {327, "#h7452bf2631f199da"}, {328, "#h7452a62631f16f5f"}, {329, "#hc592b2de171511f7"},
};
