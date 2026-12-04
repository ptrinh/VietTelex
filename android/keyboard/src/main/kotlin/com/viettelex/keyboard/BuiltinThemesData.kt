// Sinh bởi Scripts/gen-builtin-themes.py từ themes/builtin-themes.json — KHÔNG sửa tay.
package com.viettelex.keyboard

/** Theme có sẵn (trừ Hệ thống / Kính — vẽ theo nền tảng) dạng JSON, đọc một lần ([BuiltinThemes]). */
internal object BuiltinThemesData {
    const val JSON = """
{
  "v": 1,
  "themes": [
    {
      "v": 1, "id": "oled", "name": {"vi": "Tối OLED", "en": "OLED Dark"},
      "light": {"bg": "#000000", "key": "#1C1C1E", "special": "#3A3A3C", "ink": "#FFFFFF",
                "accent": "#0A84FF", "balloon": "#2C2C2E", "trail": "#99FFFFFF"},
      "dark": "same"
    },
    {
      "v": 1, "id": "contrast", "name": {"vi": "Tương phản cao", "en": "High Contrast"},
      "light": {"bg": "#000000", "key": "#141414", "special": "#4D4D4D", "ink": "#FFFFFF",
                "accent": "#FFD60A", "border": "#D8FFFFFF", "trail": "#FFD60A"},
      "dark": "same"
    },
    {
      "v": 1, "id": "peach", "name": {"vi": "Hồng đào", "en": "Peach"},
      "light": {"bg": "#FBE3E1", "key": "#FFF8F7", "special": "#F1C4BF", "ink": "#4A2226", "accent": "#C2505A"},
      "dark": {"bg": "#2A1A1C", "key": "#45292D", "special": "#5C3A3F", "ink": "#FBE3E1", "accent": "#C2505A"}
    },
    {
      "v": 1, "id": "mint", "swipeSound": "birds", "name": {"vi": "Bạc hà", "en": "Mint"},
      "light": {"bg": "#D9F2E7", "key": "#F6FFFA", "special": "#AFDDC9", "ink": "#173B30", "accent": "#1F7A5C"},
      "dark": {"bg": "#10241D", "key": "#1D3B30", "special": "#2A5244", "ink": "#D9F2E7", "accent": "#1F7A5C"}
    },
    {
      "v": 1, "id": "sky", "name": {"vi": "Trời xanh", "en": "Sky"},
      "light": {"bg": "#DAE9F8", "key": "#F6FAFF", "special": "#B3CFEE", "ink": "#14304C", "accent": "#2C6BB8"},
      "dark": {"bg": "#111E2E", "key": "#1E324A", "special": "#2B4566", "ink": "#DAE9F8", "accent": "#2C6BB8"}
    },
    {
      "v": 1, "id": "lavender", "name": {"vi": "Oải hương", "en": "Lavender"},
      "light": {"bg": "#E8E2F6", "key": "#FBF9FF", "special": "#CBBFEA", "ink": "#2C2345", "accent": "#6A48C4"},
      "dark": {"bg": "#1C1830", "key": "#2E2848", "special": "#403862", "ink": "#E8E2F6", "accent": "#6A48C4"}
    },
    {
      "v": 1, "id": "blackHeart", "name": {"vi": "Tim đen", "en": "Black Heart"},
      "light": {"bg": "#000000", "key": "#1A1A1A", "special": "#333333", "ink": "#FFFFFF", "accent": "#E63E7A",
                "deco": {"motif": "hearts", "color": "#8CFF6FA3"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "greenFloral", "swipeSound": "birds", "swipe": "petals", "name": {"vi": "Hoa xanh", "en": "Green Blossom"},
      "light": {"bg": "#EEF6EF", "key": "#FFFFFF", "special": "#DCEEDF", "ink": "#256B42", "accent": "#2E8B57",
                "border": "#4CAF6E", "deco": {"motif": "flowers", "color": "#596DBE8A"}},
      "dark": {"bg": "#0F1D15", "key": "#16291E", "special": "#21392A", "ink": "#9EE0B6", "accent": "#2E8B57",
               "border": "#CC4CAF6E", "deco": {"motif": "flowers", "color": "#474CAF6E"}}
    },
    {
      "v": 1, "id": "sage", "swipeSound": "birds", "name": {"vi": "Xanh lá", "en": "Sage"},
      "light": {"bg": "#E4EBE2", "key": "#FBFCFA", "special": "#93AB8C", "ink": "#24331F", "accent": "#5E7F55",
                "fn": "#A9BFA3"},
      "dark": {"bg": "#161C15", "key": "#2A3328", "special": "#3A4A36", "ink": "#E4EDE1", "accent": "#5E7F55",
               "fn": "#4A5E45"}
    },
    {
      "v": 1, "id": "neon", "name": {"vi": "Neon", "en": "Neon"}, "swipe": "neon", "effect": "keyglow",
      "light": {"bg": "#05080A", "key": "#0E2A2E", "special": "#15393E", "ink": "#5FF5E8", "accent": "#00BFB2",
                "border": "#B200E5D4"},
      "dark": "same"
    },
    {
      "v": 1, "id": "pink", "name": {"vi": "Hồng", "en": "Pink"}, "corner": 70,
      "light": {"bg": "#FCDDE8", "key": "#FFF5F9", "special": "#F6B8CE", "ink": "#5A1F38", "accent": "#D94680"},
      "dark": {"bg": "#2B1520", "key": "#472335", "special": "#5E2F46", "ink": "#FCDDE8", "accent": "#D94680"}
    },
    {
      "v": 1, "id": "tet", "name": {"vi": "Tết", "en": "Lunar New Year"}, "tags": ["interactive"], "sound": "phao", "effect": "keyword", "swipe": "calligraphy",
      "light": {"bg": "#8E1010", "key": "#B71C1C", "special": "#7A0D0D", "ink": "#FFD54F", "accent": "#F9A825",
                "accentInk": "#7F0000", "fn": "#9C1414", "fnInk": "#FFCA28", "deco": {"motif": "mai", "color": "#33FFD54F"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "tetMai", "name": {"vi": "Tết mai vàng", "en": "Golden Apricot Tết"}, "tags": ["interactive"], "sound": "phao", "effect": "keyword", "swipe": "petals",
      "light": {"bg": "#FFF3D6", "key": "#FFFDF6", "special": "#F3D9A4", "ink": "#7A1414", "accent": "#C62828",
                "fn": "#F6E2B3", "fnInk": "#B71C1C", "deco": {"motif": "mai", "color": "#CCE5A000"}},
      "dark": {"bg": "#2B1608", "key": "#47260F", "special": "#5E3418", "ink": "#FFE6A6", "accent": "#C62828",
               "fn": "#3A1E0C", "fnInk": "#FFC94A", "deco": {"motif": "mai", "color": "#66FFC107"}}
    },
    {
      "v": 1, "id": "xmas", "name": {"vi": "Giáng sinh", "en": "Christmas"}, "sound": "jingle", "effect": "snow", "swipe": "stardust", "swipeSound": "wand",
      "light": {"bg": "#0B3320", "key": "#17573A", "special": "#0F4229", "ink": "#FFFFFF", "accent": "#D32F2F",
                "fn": "#124A30", "fnInk": "#FFD54F", "deco": {"motif": "snowflake", "color": "#52FFFFFF"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "xmasSnow", "name": {"vi": "Giáng sinh tuyết", "en": "Snowy Christmas"}, "sound": "jingle", "effect": "snow", "swipe": "stardust", "swipeSound": "wand",
      "light": {"bg": "#E6F1FA", "key": "#FFFFFF", "special": "#C3DAEE", "ink": "#12324F", "accent": "#D32F2F",
                "fn": "#D6E7F5", "fnInk": "#B71C1C", "deco": {"motif": "snowflake", "color": "#996FA8D6"}},
      "dark": {"bg": "#0C1A2C", "key": "#1B2F49", "special": "#28425F", "ink": "#E6F1FA", "accent": "#D32F2F",
               "fn": "#15263D", "fnInk": "#FFD54F", "deco": {"motif": "star", "color": "#66FFD54F"}}
    },
    {
      "v": 1, "id": "piano", "swipeSound": "notes", "swipe": "keys", "name": {"vi": "Piano", "en": "Piano"}, "tags": ["interactive"], "sound": "piano",
      "light": {"bg": "#000000", "key": "#FAFAF7", "special": "#85827B", "ink": "#111111", "accent": "#A4161A",
                "fn": "#111111", "fnInk": "#FFFFFF", "border": "#33FFFFFF", "deco": {"motif": "notes", "color": "#66D4AF37"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "sen", "name": {"vi": "Sen Việt", "en": "Vietnamese Lotus"}, "sound": "dantranh", "effect": "petal", "swipe": "petals", "swipeSound": "flute",
      "light": {"bg": "#FCE4EC", "key": "#FFFFFF", "special": "#F8BBD0", "ink": "#14421A", "accent": "#EC6A9C",
                "accentInk": "#33091C", "fn": "#2E7D32", "fnInk": "#FFFFFF", "deco": {"motif": "lotus", "color": "#66EC6A9C"}},
      "dark": {"bg": "#0D1A11", "key": "#1E3324", "special": "#2E4A35", "ink": "#FCE4EC", "accent": "#EC6A9C",
               "accentInk": "#33091C", "fn": "#15281B", "fnInk": "#F48FB1", "deco": {"motif": "lotus", "color": "#66F48FB1"}}
    },
    {
      "v": 1, "id": "typewriter", "name": {"vi": "Máy chữ cổ", "en": "Vintage Typewriter"}, "corner": 80, "swipe": "brush", "swipeSound": "pencil",
      "font": {"name": "Xanh Mono", "url": "https://viettelex.com/fonts/XanhMono-Regular.ttf",
               "sha256": "f53d8d88b3f35f150c3b4797ab8998afc211d1892b9f8290661cb5fef0bc377e"},
      "sound": "typewriter", "effect": "ink",
      "light": {"bg": "#EFE6D2", "key": "#FBF6E9", "special": "#E3D7BD", "ink": "#3A2A1C", "accent": "#8B3A1E",
                "fn": "#E6DAC1", "fnInk": "#3A2A1C", "border": "#668A7356"},
      "dark": {"bg": "#231B13", "key": "#3A2E22", "special": "#4B3C2C", "ink": "#F3E8D2", "accent": "#8B3A1E",
               "fn": "#2E241A", "fnInk": "#F3E8D2", "border": "#66C9A97C"}
    },
    {
      "v": 1, "id": "rgb", "name": {"vi": "Gaming RGB", "en": "Gaming RGB"}, "tags": ["interactive"], "corner": 30, "swipe": "rainbow", "swipeSound": "lightning",
      "sound": "mechanical", "effect": "glitch",
      "light": {"bg": "#0A0A0F", "key": "#15151C", "special": "#1F1F28", "ink": "#F2F2F7", "accent": "#7C4DFF",
                "fn": "#101016", "fnInk": "#E0E0EA", "borderFx": "rainbow"},
      "dark": "same"
    },
    {
      "v": 1, "id": "space", "name": {"vi": "Vũ trụ", "en": "Outer Space"}, "tags": ["interactive"], "sound": "scifi", "effect": "plasma", "swipe": "stardust", "swipeSound": "plasma",
      "light": {"bg": "#070B1E", "key": "#141A33", "special": "#1C2445", "ink": "#E8ECFF", "accent": "#3D5AFE",
                "fn": "#10162C", "fnInk": "#B8C4FF",
                "deco": {"motif": "starfield", "color": "#5CFFFFFF", "density": 140}},
      "dark": "same"
    },
    {
      "v": 1, "id": "trungthu", "swipeSound": "flute", "swipe": "firefly", "name": {"vi": "Trung Thu", "en": "Mid-Autumn"}, "sound": "trong", "effect": "lantern",
      "light": {"bg": "#0B1636", "key": "#1A2A57", "special": "#13214A", "ink": "#FFF1D0", "accent": "#F59E2B",
                "accentInk": "#2B1300", "fn": "#142352", "fnInk": "#FFC857",
                "deco": {"motif": "lantern", "alt": "moon", "color": "#73FFB347"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "valentine", "swipe": "petals", "name": {"vi": "Valentine", "en": "Valentine"}, "sound": "pop", "effect": "heart",
      "light": {"bg": "#FFE3E8", "key": "#FFFFFF", "special": "#FFC2CF", "ink": "#9B1035", "accent": "#D81B4A",
                "fn": "#FFD3DC", "fnInk": "#B0123D", "deco": {"motif": "hearts", "color": "#4DE8436A"}},
      "dark": {"bg": "#2A0610", "key": "#4E0D20", "special": "#6B1430", "ink": "#FFE9EE", "accent": "#D81B4A",
               "fn": "#3D0918", "fnInk": "#FF9AB5", "deco": {"motif": "hearts", "color": "#73FF3D6E"}}
    },
    {
      "v": 1, "id": "halloween", "name": {"vi": "Halloween", "en": "Halloween"}, "sound": "boo", "effect": "smoke", "swipe": "electric", "swipeSound": "lightning",
      "light": {"bg": "#120A1C", "key": "#2A1840", "special": "#1E1030", "ink": "#FFE8CC", "accent": "#FF7A1A",
                "accentInk": "#1A0A00", "fn": "#24123A", "fnInk": "#FF9A3C",
                "deco": {"motif": "pumpkin", "alt": "bat", "color": "#80FF7A1A"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "guitar", "swipeSound": "notes", "swipe": "keys", "name": {"vi": "Ghi-ta", "en": "Guitar"}, "tags": ["interactive"], "sound": "guitar", "effect": "string",
      "light": {"bg": "#DDA35C", "key": "#4A2A1C", "special": "#6B4030", "ink": "#F6EBD5", "accent": "#E8A93A",
                "accentInk": "#2A1606", "fn": "#351D13", "fnInk": "#F2C46D",
                "deco": {"motif": "strings", "alt": "inlay", "color": "#D9FBF1DC"}, "spaceDeco": "soundhole"},
      "dark": {"bg": "#1A1009", "key": "#4A2A1C", "special": "#6B4030", "ink": "#F6EBD5", "accent": "#E8A93A",
               "accentInk": "#2A1606", "fn": "#351D13", "fnInk": "#F2C46D",
               "deco": {"motif": "strings", "alt": "inlay", "color": "#73C9A46A"}, "spaceDeco": "soundhole"}
    },
    {
      "v": 1, "id": "mole", "swipeSound": "cat", "name": {"vi": "Đập chuột", "en": "Whack-a-mole"}, "tags": ["interactive"], "corner": 80, "sound": "bop", "game": "mole",
      "light": {"bg": "#3D7A24", "key": "#7A4A2A", "special": "#5C3820", "ink": "#FFF4DC", "accent": "#F4C542",
                "accentInk": "#3B2410", "fn": "#5C3820", "fnInk": "#FFE3A3", "border": "#3A2212",
                "deco": {"motif": "flowers", "color": "#73245214"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "neutral", "name": {"vi": "Xám trung tính", "en": "Neutral Grey"},
      "light": {"bg": "#E8EAED", "key": "#FFFFFF", "special": "#D2D5DA", "ink": "#1F1F1F", "accent": "#5F6368"},
      "dark": {"bg": "#202124", "key": "#3C4043", "special": "#2D2E31", "ink": "#E8EAED", "accent": "#9AA0A6",
               "accentInk": "#202124"}
    },
    {
      "v": 1, "id": "pixel", "name": {"vi": "Pixel 8-bit", "en": "Pixel 8-bit"}, "corner": 0, "font": "pixel", "keyShape": "pixel",
      "sound": "chip", "effect": "flash", "swipe": "neon",
      "light": {"bg": "#0B1F0B", "key": "#1C3A1C", "special": "#2C522C", "ink": "#C6E86A", "accent": "#306230",
                "accentInk": "#E0F8D0", "fn": "#132B13", "fnInk": "#9BBC0F", "border": "#669BBC0F",
                "deco": {"motif": "pixel", "color": "#4D9BBC0F"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "sea", "swipeSound": "waves", "name": {"vi": "Biển", "en": "Sea"}, "tags": ["interactive"], "corner": 60, "sound": "water", "effect": "sea",
      "light": {"bg": "#CDEBF2", "key": "#FFF9EF", "special": "#EED9B7", "ink": "#0B3C5D", "accent": "#0E7C93",
                "fn": "#E9D4AE", "fnInk": "#0B3C5D", "deco": {"motif": "waves", "alt": "bubbles", "color": "#730E7C93"}},
      "dark": {"bg": "#05263A", "key": "#0F3D58", "special": "#175676", "ink": "#E3F6FB", "accent": "#0E7C93",
               "fn": "#0A3049", "fnInk": "#F2DFC0", "deco": {"motif": "waves", "alt": "bubbles", "color": "#598FD3E3"}}
    },
    {
      "v": 1, "id": "timeOfDay", "name": {"vi": "Theo giờ", "en": "Time of day"},
      "light": {"bg": "#CFE6FA", "key": "#FFFFFF", "special": "#A8CDEF", "ink": "#0E3557", "accent": "#3567D6",
                "fn": "#B8D8F5", "fnInk": "#0E3557"},
      "dark": {"bg": "#0B1430", "key": "#1B2648", "special": "#2A3870", "ink": "#E6ECFF", "accent": "#3567D6",
               "fn": "#121C3B", "fnInk": "#C9D4FF", "deco": {"motif": "star", "color": "#4DFFFFFF"}},
      "schedule": [
        {"from": "05:00", "palette": {"bg": "#F9D5C6", "key": "#FFF7F2", "special": "#F2BBA6", "ink": "#4A2338",
                                      "accent": "#C2557A", "fn": "#F6C8B5", "fnInk": "#5A2A44"}},
        {"from": "07:00", "palette": {"bg": "#CFE6FA", "key": "#FFFFFF", "special": "#A8CDEF", "ink": "#0E3557",
                                      "accent": "#3567D6", "fn": "#B8D8F5", "fnInk": "#0E3557"}},
        {"from": "17:00", "palette": {"bg": "#F5B27A", "key": "#FFF0E0", "special": "#EDB98C", "ink": "#4B1D3F",
                                      "accent": "#B5482F", "fn": "#F3C49B", "fnInk": "#4B1D3F"}},
        {"from": "19:00", "palette": {"bg": "#0B1430", "key": "#1B2648", "special": "#2A3870", "ink": "#E6ECFF",
                                      "accent": "#3567D6", "fn": "#121C3B", "fnInk": "#C9D4FF",
                                      "deco": {"motif": "star", "color": "#4DFFFFFF"}}}
      ]
    },
    {
      "v": 1, "id": "ai", "name": {"vi": "AI", "en": "AI"}, "tags": ["interactive"], "sound": "ai", "effect": "tokens", "swipe": "matrix",
      "buddy": {"character": "ai", "size": 5},
      "light": {"bg": "#070A18", "key": "#1B2140", "special": "#2A2452", "ink": "#F5F3FF", "accent": "#8B5CF6",
                "fn": "#141A33", "fnInk": "#A5F3FC", "balloon": "#232A52", "trail": "#CC22D3EE",
                "borderFx": "aurora", "deco": {"motif": "neural", "color": "#5967E8F9"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "nightclub", "name": {"vi": "Neon Night Club", "en": "Neon Night Club"}, "tags": ["interactive"],
      "sound": "club", "effect": "dancefloor", "swipe": "neon", "photoFx": "spotlight",
      "light": {"bg": "#07020D", "key": "#170A24", "special": "#241038", "ink": "#FBEFFF", "accent": "#FF2FD0",
                "accentInk": "#1A0016", "fn": "#10061C", "fnInk": "#2FE6FF", "border": "#E6FF2FD0"},
      "dark": "same"
    },
    {
      "v": 1, "id": "trippy", "name": {"vi": "Ảo giác", "en": "Psychedelic"}, "tags": ["interactive"],
      "sound": "dream", "effect": "kaleido", "swipe": "kaleidoscope",
      "light": {"bg": "#160A33", "key": "#B32A1758", "special": "#C23B2170", "ink": "#FFFFFF", "accent": "#C084FC",
                "accentInk": "#1A0633", "fn": "#B3221448", "fnInk": "#F0ABFC", "balloon": "#3B2270", "trail": "#CCF0ABFC",
                "borderFx": "hueflow", "deco": {"motif": "swirl", "color": "#66C4B5FD"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "drift", "swipeSound": "flute", "name": {"vi": "Lạc trôi", "en": "Adrift"}, "tags": ["interactive"], "corner": 60,
      "sound": "airy", "effect": "tunnel", "swipe": "stardust", "keyMotion": "float",
      "light": {"bg": "#062B33", "bg2": "#22104A", "key": "#29FFFFFF", "special": "#40FFFFFF", "ink": "#FFFFFF",
                "accent": "#9B7BFF", "accentInk": "#14082C", "fn": "#1AFFFFFF", "fnInk": "#A8F0E6",
                "border": "#66C9B8FF", "balloon": "#2A2350", "trail": "#CC5EEAD4",
                "deco": {"motif": "starfield", "color": "#47E8F6FF", "density": 120}},
      "dark": "same"
    },
    {
      "v": 1, "id": "mo", "name": {"vi": "Gõ mõ", "en": "Wooden Fish"}, "tags": ["interactive"],
      "sound": "mo", "effect": "merit",
      "light": {"bg": "#C9A27A", "key": "#6B4226", "special": "#4E2F1A", "ink": "#FFF3DC", "accent": "#E8A317",
                "accentInk": "#3A1E00", "fn": "#4E2F1A", "fnInk": "#FFD27A", "deco": {"motif": "lotus", "color": "#4D8A5A2B"}},
      "dark": {"bg": "#2E1B10", "key": "#5A3A22", "special": "#3E2616", "ink": "#FFF3DC", "accent": "#E8A317",
               "accentInk": "#3A1E00", "fn": "#3E2616", "fnInk": "#FFD27A", "deco": {"motif": "lotus", "color": "#33FFD27A"}}
    },
    {
      "v": 1, "id": "stainedGlass", "name": {"vi": "Kính màu", "en": "Stained Glass"}, "tags": ["interactive"],
      "keyShape": "glass", "sound": "bell", "effect": "sunlight",
      "light": {"bg": "#141018", "key": "#1E4596", "special": "#2A2230", "ink": "#FFF6E0", "accent": "#C98A12",
                "accentInk": "#1A0F00", "fn": "#2A2230", "fnInk": "#FFE3A3", "border": "#FF0B0A0C"},
      "dark": "same"
    },
    {
      "v": 1, "id": "rainyNight", "swipeSound": "waves", "name": {"vi": "Mưa đêm", "en": "Rainy Night"}, "sound": "rain", "effect": "rain", "swipe": "firefly",
      "light": {"bg": "#161E2B", "key": "#B32C3A50", "special": "#CC223042", "ink": "#F3EAD9", "accent": "#E9A84E",
                "accentInk": "#2A1A06", "fn": "#CC1E2A3A", "fnInk": "#FFD08A", "border": "#40D6E4F5",
                "balloon": "#2B394E", "trail": "#B3FFE2B8", "deco": {"motif": "bokeh", "color": "#38FFD59A"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "gym", "name": {"vi": "Gym", "en": "Gym"}, "tags": ["interactive"],
      "sound": "plate", "effect": "reps", "swipe": "neon", "swipeSound": "whip",
      "light": {"bg": "#16191C", "key": "#2A2E33", "special": "#3A3F45", "ink": "#FFFFFF", "accent": "#C6FF1A",
                "accentInk": "#141A00", "fn": "#202327", "fnInk": "#D4FF3A", "balloon": "#3A3F45", "trail": "#CCC6FF1A",
                "border": "#99C6FF1A", "deco": {"motif": "treadplate", "color": "#4D8A9299"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "zodiac", "name": {"vi": "Cung hoàng đạo", "en": "Zodiac"}, "tags": ["interactive"], "variant": "zodiac",
      "sound": "twinkle", "effect": "constellation", "swipe": "stardust", "swipeSound": "wand",
      "light": {"bg": "#120A1F", "key": "#2A1530", "special": "#3D1C38", "ink": "#FFF4E6", "accent": "#FF7A2F",
                "accentInk": "#1A0A00", "fn": "#1E1028", "fnInk": "#FFC857", "deco": {"motif": "starfield", "color": "#66FFD9A0"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "pride", "name": {"vi": "Tự hào", "en": "Pride"}, "tags": ["interactive"], "variant": "pride",
      "sound": "pop", "effect": "rainbowburst", "swipe": "rainbow",
      "light": {"bg": "#0E0E14", "key": "#1E1E28", "special": "#2C2C3A", "ink": "#FFFFFF", "accent": "#FF8C00",
                "accentInk": "#1A0A00", "fn": "#16161F", "fnInk": "#FFED00", "borderFx": "aurora",
                "deco": {"motif": "hearts", "color": "#26FFFFFF"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "football", "name": {"vi": "Bóng đá", "en": "Football"}, "tags": ["interactive"], "corner": 30,
      "sound": "thump", "effect": "goal",
      "light": {"bg": "#4E9F3D", "key": "#FFFFFF", "special": "#DDEBD8", "ink": "#102114", "accent": "#C62828",
                "fn": "#14281A", "fnInk": "#FFFFFF", "deco": {"motif": "pitch", "color": "#4DFFFFFF"}},
      "dark": {"bg": "#1B4D20", "key": "#1C2620", "special": "#2A362E", "ink": "#F4FFF2", "accent": "#C62828",
               "fn": "#0F1712", "fnInk": "#FFD54F", "deco": {"motif": "pitch", "color": "#38FFFFFF"}}
    },
    {
      "v": 1, "id": "aquarium", "swipeSound": "waves", "name": {"vi": "Bể cá", "en": "Aquarium"}, "tags": ["interactive"], "corner": 50,
      "sound": "bloop", "effect": "fishfeed",
      "light": {"bg": "#0B3D66", "key": "#2BFFFFFF", "special": "#59041E36", "ink": "#FFFFFF", "accent": "#FF9F1C",
                "accentInk": "#1A1000", "fn": "#59041E36", "fnInk": "#BDF2FF", "border": "#4DFFFFFF", "balloon": "#0E4A78",
                "deco": {"motif": "aquarium", "color": "#12FFFFFF"}},
      "dark": "same"
    },
    {
      "v": 1, "id": "cafe", "name": {"vi": "Cà phê sữa đá", "en": "Iced Coffee"}, "tags": ["interactive"], "corner": 40,
      "sound": "clink", "effect": "ice",
      "light": {"bg": "#EAD7B8", "key": "#D9FFFFFF", "special": "#B3F3E6D6", "ink": "#3B2416", "accent": "#6F4E37",
                "fn": "#B3F3E6D6", "fnInk": "#3B2416", "border": "#99FFFFFF",
                "deco": {"motif": "cafe", "color": "#40FFFFFF"}},
      "dark": {"bg": "#2A1A12", "key": "#33FFFFFF", "special": "#26FFFFFF", "ink": "#F6E7CF", "accent": "#6F4E37",
               "fn": "#26FFFFFF", "fnInk": "#F6E7CF", "border": "#4DFFFFFF", "balloon": "#4A3424",
               "deco": {"motif": "cafe", "color": "#26FFFFFF"}}
    },
    {
      "v": 1, "id": "iphone", "name": {"vi": "Kiểu iPhone", "en": "iPhone style"}, "corner": 30,
      "light": {"bg": "#D1D4DB", "key": "#FFFFFF", "special": "#ABB1BA", "ink": "#000000", "accent": "#007AFF"},
      "dark": {"bg": "#2B2B2D", "key": "#6B6B6E", "special": "#464648", "ink": "#FFFFFF", "accent": "#007AFF"}
    }
  ]
}
"""
}
