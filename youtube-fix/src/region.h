/* Which videos are shown depends on Settings > General > International > Region Format. The source knows no countries and no languages, so
 * every country has words that bring its own videos, and titles in another language are then left out. A search is also made with the name of
 * the language, which finds channels with their own translation, such as "MrBeast in Russian". */
static char cc[3] = "US", cname[64];                         /* set by the hook */
typedef struct { const char *c, *w[3], *must, *bad, *stop, *say, *mark; } Land;
/* c: countries. w: searches for Featured, Most Viewed, Top Rated ("|" between several, 0: as the one before). must: letters only this language has.
 * bad: letters it does not have. stop: its short words. say: added to a search. mark: how a translated channel is called. */
#define ES "|el|la|los|las|que|en|con|por|mi|un|una|y|del|para|es|al|se|su|", "en español", "español|espanol|latino"
#define FR "|le|la|les|des|du|et|un|une|dans|pour|avec|je|est|sur|au|en|qui|ce|", "en français", "français|francais"
#define DE "|der|die|das|und|ist|ich|mit|im|ein|eine|nicht|von|den|dem|auf|wir|zu|so|", "deutsch", "deutsch"
#define PT "|o|os|as|que|com|uma|um|para|em|do|da|dos|no|na|e|", "em português", "portugu|brasil"
#define EN "", "", ""
#define AR "", "بالعربية", "عرب|arab"
static const Land lands[] = {
  {"US", {"Jimmy Fallon|NBA highlights|Good Morning America", "NFL|Saturday Night Live|American", "America's Got Talent|ESPN|Jimmy Kimmel"}, 0, 0, EN},
  {"GB", {"BBC|Sky Sports Premier League|Good Morning Britain", "Sidemen|ITV|Channel 4 News", "Britain's Got Talent|Taskmaster|Graham Norton"}, 0, 0, EN},
  {"CA", {"CBC|Canada", "NHL highlights|Toronto|Canada", "CTV News|Just For Laughs Gags|Vancouver"}, 0, 0, EN}, {"AU", {"7NEWS Australia|ABC Australia", "Australia|AFL", "MasterChef Australia|NRL"}, 0, 0, EN},
  {"IE", {"RTE|Ireland", "Irish|Dublin", 0}, 0, 0, EN}, {"NZ", {"1News|New Zealand", "New Zealand|All Blacks", 0}, 0, 0, EN},
  {"NG", {"Nollywood|Nigeria", "Nigerian movies|Nigeria", "Afrobeats|Nigerian comedy"}, 0, 0, EN}, {"KE", {"Citizen TV Kenya|Nairobi", "Kenya news|Kenyan comedy", "Kenyan music|Churchill Show"}, 0, 0, EN},
  {"ZA", {"SABC News|Mzansi", "eNCA|South African comedy", "Amapiano|Springboks"}, 0, 0, EN}, {"GH", {"Ghana|Joy News", "Ghana music|Accra", 0}, 0, 0, EN}, {"TZ", {"Tanzania|Bongo Flava", "Diamond Platnumz|Azam TV", 0}, 0, 0, EN},
  {"RU", {"новая серия|влог", "шоу|сериал|футбол", "юмор|песня"}, 0, "іїєґәғқңөұүһў", "", "на русском", "русск|russia|рус"}, {"BY", {"Беларусь|Минск", "шоу|сериал|футбол", "юмор|песня"}, 0, "їєґәғқңөұүһ", "", "на русском", "русск|russia|рус"},
  {"KZ", {"қазақша|жаңа серия", "қазақша|Қазақстан", "қазақша ән|қазақша әзіл"}, "әғқңөұүһі", 0, "", "қазақша", "қазақ|kazakh"}, {"UA", {"українською|нова серія", "українською|Україна", "гумор українською|українська музика"}, "іїєґ", "ыэъё", "", "українською", "україн|ukrain"},
  {"KG", {"кыргызча", "Кыргызстан", "кыргызча ыр"}, "ңөү", 0, "", "кыргызча", "кыргыз|kyrgyz"}, {"TJ", {"тоҷикӣ", "Тоҷикистон", 0}, "ҷҳқғӯӣ", 0, "", "тоҷикӣ", "тоҷик"}, {"MN", {"монгол", 0, 0}, "өү", 0, "", "монгол", "монгол|mongol"},
  {"BG", {"България", "българско", 0}, 0, "ыэёіїє", "", "на български", "българ|bulgaria"}, {"RS", {"Srbija", "Србија", 0}, "ђћчшžšćčđ", 0, "|je|i|u|na|se|za|sa|od|", "srpski", "srpski|srbija|србија"}, {"MK", {"Македонија", 0, 0}, 0, "ыэёъ", "", "македонски", "македон"},
  {"UZ", {"o'zbekcha|uzbek kino", "O'zbekiston|uzbek", 0}, 0, 0, "|va|bu|bilan|uchun|yangi|uzbek|o'zbek|", "o'zbekcha", "uzbek|o'zbek"}, {"AZ", {"Azərbaycan", "azərbaycanca", 0}, "ə", 0, "", "azərbaycanca", "azərb|azerb"},
  {"AM", {"հայերեն", "Հայաստան", 0}, 0, 0, "", "հայերեն", "հայ|armenia"}, {"GE", {"ქართულად", "საქართველო", 0}, 0, 0, "", "ქართულად", "ქართ|georgia"},
  {"DE", {"heute show|deutsch", "Deutschland|Bundesliga", "Comedy deutsch|Musik deutsch"}, "äöüß", 0, DE}, {"AT", {"Österreich|ORF", "Wien|Österreich", 0}, "äöüß", 0, DE}, {"CH", {"Schweiz|SRF", "Schweiz|Zürich", 0}, "äöüß", 0, DE},
  {"FR", {"nouvel épisode|français", "émission|TF1|Ligue 1", "humour français|chanson française"}, "éèêàçùôî", 0, FR}, {"BE", {"Belgique|RTBF", "Bruxelles|Belgique", 0}, "éèêàçùôî", 0, FR}, {"CI SN CM", {"Afrique|Côte d'Ivoire", "Cameroun|Sénégal", 0}, "éèêàçùôî", 0, FR},
  {"ES", {"España|nuevo capítulo", "La Liga|Madrid", "humor español|música española"}, "ñáéíóú¿¡", 0, ES}, {"MX", {"México|nuevo capítulo", "Televisa|México", "comedia mexicana|música mexicana"}, "ñáéíóú¿¡", 0, ES}, {"AR", {"Argentina|El Trece", "Argentina|Buenos Aires", 0}, "ñáéíóú¿¡", 0, ES},
  {"CO", {"Colombia|Caracol", "Colombia|Bogotá", 0}, "ñáéíóú¿¡", 0, ES}, {"CL", {"Chile|Santiago de Chile", "Chile|Chilevisión", 0}, "ñáéíóú¿¡", 0, ES}, {"PE", {"Perú|Lima Perú", "América Televisión Perú|Perú", 0}, "ñáéíóú¿¡", 0, ES}, {"VE", {"Venezuela", "Caracas|Venezuela", 0}, "ñáéíóú¿¡", 0, ES},
  {"BR", {"Brasil|novo episódio", "Brasileirão|vídeo", "humor brasileiro|música brasileira"}, "ãõçáéíóúâê", 0, PT}, {"PT", {"Portugal|SIC", "RTP|Benfica", 0}, "ãõçáéíóúâê", 0, PT},
  {"IT", {"nuovo episodio|italiano", "Italia|Serie A", "comicità italiana|musica italiana"}, "èàòùì", 0, "|il|di|che|per|con|un|una|sono|del|della|la|e|non|al|le|gli|", "in italiano", "italiano"},
  {"NL", {"Nederland|NOS", "nederlands|Eredivisie", 0}, "ĳ", 0, "|de|het|een|en|van|ik|met|voor|is|niet|op|naar|", "nederlands", "nederland|dutch"}, {"PL", {"polski|nowy odcinek", "Polska|Ekstraklasa", 0}, "ąćęłńśźż", 0, "|i|w|na|z|do|nie|jest|to|", "po polsku", "polsk|poland"},
  {"CZ", {"česky|Česko", "Praha|česky", 0}, "ěščřžýůďťň", 0, "|je|na|se|v|jak|", "česky", "česk|czech"}, {"SK", {"slovensky|Slovensko", "Bratislava|Slovensko", 0}, "ľĺŕôäščťžýď", 0, "|je|na|sa|v|ako|", "slovensky", "slovens"}, {"HU", {"magyar|magyarul", "Magyarország|Budapest", 0}, "őűöüáéí", 0, "|a|az|egy|és|nem|", "magyarul", "magyar"},
  {"RO MD", {"România|Moldova", "București|Moldova", 0}, "ășțâîşţ", 0, "|și|la|cu|din|în|de|nu|pe|", "în română", "român|romania"}, {"HR", {"Hrvatska", "Zagreb|Hrvatska", 0}, "čćšžđ", 0, "|je|i|u|na|se|za|", "hrvatski", "hrvat"}, {"GR", {"Ελλάδα|ελληνικά", "Αθήνα|Ελλάδα", 0}, 0, 0, "", "ελληνικά", "ελλην|greek"},
  {"SE", {"svenska|Sverige", "Stockholm|Sverige", 0}, "åäö", 0, "|och|på|en|med|är|jag|i|", "svenska", "svensk"}, {"NO", {"norsk|Norge", "Oslo|Norge", 0}, "æøå", 0, "|og|på|en|med|er|jeg|i|", "norsk", "norsk|norge"}, {"DK", {"dansk|Danmark", "København|Danmark", 0}, "æøå", 0, "|og|på|en|med|er|jeg|i|", "dansk", "dansk|danmark"},
  {"FI", {"suomi|suomeksi", "Suomi|Helsinki", 0}, "äö", 0, "|ja|on|ei|se|", "suomeksi", "suom"}, {"EE", {"eesti|Eesti", "Tallinn|Eesti", 0}, "õäöü", 0, "|ja|on|ei|", "eesti keeles", "eesti"}, {"LV", {"latviešu|Latvija", "Rīga|Latvija", 0}, "āčēģīķļņšūž", 0, "|un|ar|ir|", "latviski", "latv"}, {"LT", {"lietuviškai|Lietuva", "Vilnius|Lietuva", 0}, "ąčęėįšųūž", 0, "|ir|su|yra|", "lietuviškai", "lietuv"},
  {"TR", {"yeni bölüm|Türkiye", "Türkiye|Süper Lig", "komedi türkçe|türkçe müzik"}, "ğışçöüİ", 0, "|ve|bir|bu|ile|için|ne|", "türkçe", "türk|turk"}, {"IL", {"ישראל|בעברית", "ישראל|כאן", 0}, 0, 0, "", "בעברית", "עברית|israel"},
  {"EG", {"مصر|مسلسل مصري", "مصر|الأهلي", 0}, 0, "پچژگٹڈڑ", AR}, {"SA", {"السعودية|الرياض", "السعودية|الهلال", 0}, 0, "پچژگٹڈڑ", AR}, {"AE", {"الإمارات|دبي", "الإمارات", 0}, 0, "پچژگٹڈڑ", AR}, {"MA", {"المغرب|مسلسل مغربي", "المغرب|الدار البيضاء", 0}, 0, "پچژٹڈڑ", AR},
  {"DZ", {"الجزائر", "الجزائر|وهران", 0}, 0, "پچژٹڈڑ", AR}, {"TN", {"تونس", "تونس|مسلسل تونسي", 0}, 0, "پچژٹڈڑ", AR}, {"IQ", {"العراق|بغداد", "العراق", 0}, 0, "پژٹڈڑ", AR}, {"IR", {"ایران|فارسی", "تهران|ایران", 0}, "پچژگی", "ٹڈڑ", "", "فارسی", "فارس|persian"}, {"PK", {"پاکستان|اردو", "اردو ڈرامہ|پاکستان", 0}, "ٹڈڑےں", 0, "", "in urdu", "urdu|اردو"},
  {"IN", {"हिंदी|नया एपिसोड", "हिंदी|भारत", "हिंदी कॉमेडी|हिंदी गाने"}, 0, 0, "", "in hindi", "hindi|हिंदी|हिन्दी"}, {"BD", {"বাংলা|বাংলাদেশ", "বাংলা নাটক|বাংলা", 0}, 0, 0, "", "bangla", "bangla|বাংলা"}, {"TH", {"ไทย|ตอนใหม่", "ไทย|ข่าว", 0}, 0, 0, "", "ภาษาไทย", "ไทย|thai"},
  {"VN", {"Việt Nam|tập mới", "Việt Nam|VTV", 0}, "ăâđêôơưạảấầẩậắằặẹẻếềểệịỉọỏốồổộớờởợụủứừửựỳỵỷ", 0, "", "tiếng việt", "việt|viet"}, {"ID", {"Indonesia|episode terbaru indonesia", "Indonesia|Jakarta", 0}, 0, 0, "|di|dan|yang|ini|itu|ke|dari|untuk|tidak|ada|", "bahasa indonesia", "indonesia"}, {"MY", {"Malaysia|Astro", "Malaysia|Kuala Lumpur", 0}, 0, 0, "|di|dan|yang|ini|itu|ke|dari|untuk|tak|ada|", "bahasa melayu", "malaysia|melayu"},
  {"PH", {"Pinoy|Tagalog", "GMA|ABS-CBN", 0}, 0, 0, "|ang|ng|sa|na|mga|ni|si|ako|ko|at|", "tagalog", "tagalog|pinoy"}, {"JP", {"日本|最新話", "日本|プロ野球", "お笑い|日本の音楽"}, "ぁ-ヿ", 0, "", "日本語", "日本"}, {"KR", {"한국|예능", "한국|드라마", 0}, "가-힣", 0, "", "한국어", "한국|korea"},
  {"CN", {"中文|中国", "中国|新闻", 0}, 0, "ぁ-ヿ가-힣", "", "中文", "中文|中国"}, {"TW", {"台灣|綜藝", "台灣|新聞", 0}, 0, "ぁ-ヿ가-힣", "", "中文", "中文|台灣"}, {"HK", {"香港|粵語", "香港|新聞", 0}, 0, "ぁ-ヿ가-힣", "", "中文", "中文|香港"},
};
static const Land *land(void) { static const Land any = {"", {0, 0, 0}, 0, 0, EN}; int i; const char *p; for (i = 0; i < (int)(sizeof lands / sizeof *lands); i++) for (p = lands[i].c; ; p += 3) { if (!strncmp(p, cc, 2)) return &lands[i]; if (!p[2]) break; } return &any; }
static int only_one(int tab) { const Land *l = land(); return tab && !l->w[tab]; }            /* no words of its own for this tab */
static const char *region_words(int tab) { const Land *l = land(); while (tab && !l->w[tab]) tab--; return l->w[tab] ? l->w[tab] : cname[0] ? cname : "video"; }
static void enc(const char *w, int n, char *out, int cap) { int k = 0; for (; n-- > 0 && *w && k < cap - 4; w++) if ((*w >= '0' && *w <= '9') || ((*w | 32) >= 'a' && (*w | 32) <= 'z')) out[k++] = *w; else k += snprintf(out + k, 4, "%%%02X", (u8)*w); out[k] = 0; }
static void undo(const char *p, char *d, int cap) { int k = 0; for (; *p && k < cap - 1; p++) if (*p == '%' && p[1] && p[2]) { char h[3] = {p[1], p[2], 0}; d[k++] = strtol(h, 0, 16); p += 2; } else d[k++] = *p == '+' ? ' ' : *p; d[k] = 0; }
static int letter(const char **p) {                          /* next character, Latin and Cyrillic ones in lower case */
  const u8 *s = (const u8 *)*p; int c = *s++; if (c >= 0xf0) { c = 0xffff; while ((*s & 0xc0) == 0x80) s++; } else if (c >= 0xe0 && s[0] && s[1]) { c = (c & 15) << 12 | (s[0] & 63) << 6 | (s[1] & 63); s += 2; } else if (c >= 0xc0 && *s) c = (c & 31) << 6 | (*s++ & 63);
  if (c >= 'A' && c <= 'Z') c += 32; else if (c >= 0x410 && c <= 0x42f) c += 32; else if (c == 0x401 || c == 0x451) c = 0x435; *p = (const char *)s; return c;
}
static int alphabet(int c) { return c < 0x370 ? 0 : c < 0x400 ? 1 : c < 0x530 ? 2 : c < 0x590 ? 3 : c < 0x600 ? 4 : c < 0x780 ? 5 : c < 0xa00 ? (c < 0x980 ? 10 : 11) : c < 0xe00 ? 6 : c < 0xe80 ? 7 : c < 0x10a0 ? 0 : c < 0x1100 ? 8 : c >= 0x3040 && c < 0xd7b0 ? 9 : 0; }
static int has_word(const char *t, const int *w, int n) {    /* a word of the title starts with w; a long word may end differently */
  int start = 1, c; const char *p = t; if (n > 5) n -= 2;
  while (*p) { const char *q = p; int i; if (start) { for (i = 0; i < n && *q && letter(&q) == w[i]; i++) ; if (i == n) return 1; } c = letter(&p); start = !(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c < 0xc0; }
  return 0;
}
static int any_of(const char *t, const char *set) {          /* a letter of the title is in the set; "a-z" is a range */
  int c, a, b; const char *p; if (!set) return 0;
  while (*t) { c = letter(&t); if (c < 128 && c != '-') continue; for (p = set; *p; ) { a = b = letter(&p); if (*p == '-') { p++; b = letter(&p); } if (c >= a && c <= b && c != '-') return 1; } } return 0;
}
static int marked(const char *t, const char *marks) {          /* the name contains one of the marks */
  const char *m = marks, *p, *q, *r; if (!marks || !*marks) return 0;
  for (; ; m++) { for (p = t; *p; letter(&p)) { for (q = p, r = m; *r && *r != '|' && *q; ) if (letter(&q) != letter(&r)) break; else if (!*r || *r == '|') return 1; } if (!(m = strchr(m, '|'))) return 0; }
}
static int short_words(const char *t, const char *stop) {
  char w[24] = "|"; int k = 1, n = 0; if (!stop || !*stop) return 0;
  for (; ; t++) { int c = (u8)*t; if (c >= 'A' && c <= 'Z') c += 32; if ((c >= 'a' && c <= 'z') || c >= 128 || c == '\'') { if (k < 22) w[k++] = c; else k = 23; } else { if (k > 1 && k < 23) { w[k] = '|'; w[k + 1] = 0; if (strstr(stop, w)) n++; } k = 1; if (!c) return n; } }
}
#define SOUTH_ASIA "hindi|urdu|tagalog|bangla|bengal|punjabi|tamil|telugu|india|pakistan|delhi|mumbai|peshawar|bollywood"
/* Is the title in the country's language? 2: surely, 1: it may be, 0: no. */
static int ours(const Item *v) {
  const Land *l = land(); int own = 0, in = 0, all = 0, other = 0, c, a; const char *p; if (l->say[0]) for (p = l->say; *p && !own; ) own = alphabet(letter(&p));
  if (!own || !strcmp(l->c, "IN") || !strcmp(l->c, "PK") || !strcmp(l->c, "BD")) for (p = region_words(0); *p && !own; ) own = alphabet(letter(&p));
  for (p = v->title; *p; ) { c = letter(&p); a = alphabet(c); if (a) { all++; if (a == own) in++; else other++; } else if ((c >= 'a' && c <= 'z') || (c >= 0xc0 && c < 0x250)) all++; }
  if (any_of(v->title, l->bad)) return 0;
  if (own) return in * 2 < all || !in ? marked(v->title, l->mark) || marked(v->who, l->mark) : l->must ? 1 + any_of(v->title, l->must) : 2;
  if (other || (strcmp(l->c, "PH") && (marked(v->title, SOUTH_ASIA) || marked(v->who, SOUTH_ASIA)))) return 0;
  if (!l->say[0]) return any_of(v->title, "ığşđơưəãõñßłąęćżźãß") ? 0 : 2;                    /* English */
  return any_of(v->title, l->must) || short_words(v->title, l->stop) || marked(v->title, l->mark) || marked(v->who, l->mark) ? 2 : 1;
}
/* Live broadcasts cannot be played here and are left out, and so is what came twice. */
static int clean_up(Item *v, int n) { int i, k, m = 0, live = 1; for (i = 0; i < n; i++) if (atoi(v[i].sec) > 0) live = 0; for (i = 0; i < n; i++) { if (!live && atoi(v[i].sec) <= 0) continue; for (k = 0; k < m && strcmp(v[k].id, v[i].id); k++) ; if (k < m) continue; if (m != i) v[m] = v[i]; m++; } return m; }
static int by_score(Item *v, int *score, int n, int least) { int i, k; for (i = 1; i < n; i++) { Item t = v[i]; int s = score[i]; for (k = i; k && score[k - 1] < s; k--) { v[k] = v[k - 1]; score[k] = score[k - 1]; } v[k] = t; score[k] = s; } while (n && score[n - 1] < least) n--; return n; }
/* A tab: only videos in the country's language. The others are shown only if there would be almost nothing. A channel named in the country's
 * alphabet comes first: other titles are often translated by YouTube while the video is not. */
static int arrange_list(Item *v, int n) {
  int i, sure = 0, maybe = 0, native = 0, *score; if (!(score = malloc(200 * sizeof *score))) return n; n = clean_up(v, n > 200 ? 200 : n);
  for (i = 0; i < n; i++) { int o = ours(&v[i]), al = 0; const char *p = v[i].who; while (*p && !al) al = alphabet(letter(&p)); sure += o == 2; maybe += o > 0; score[i] = o * 10000 - i + (al ? 1000 : 0); native += o == 2 && al; }
  n = by_score(v, score, n, native >= 10 ? 20500 : sure >= 8 ? 19000 : maybe >= 5 ? 9000 : -10000); free(score); return n;
}
/* A search. v[0..n) is the answer to the words as typed, v[n..n+m) the answer with the name of the language added. First the channels that
 * are translated versions of what was asked for, then both answers in turn; titles with more of the wanted words come earlier. */
static int arrange_search(Item *v, int n, int m, const char *query) {
  const Land *l = land(); int i, k, w[8][24], len[8] = {0}, nw = 0, c, own = 0, q_own = 0, t = n + m, *score; char d[600]; const char *p; if (!(score = malloc(200 * sizeof *score))) return n; undo(query, d, sizeof d);
  for (p = l->say; *p && !own; ) own = alphabet(letter(&p)); for (p = d; *p; ) { c = alphabet(letter(&p)); if (own && c == own) q_own = 1; }
  for (p = d; *p && nw < 8; ) { c = letter(&p); if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c >= 0xc0) { if (len[nw] < 24) w[nw][len[nw]++] = c; } else if (len[nw]) nw++; } if (nw < 8 && len[nw]) nw++;
  for (i = 0; i < t; i++) {
    int hit = 0, hw = 0, o = ours(&v[i]); for (k = 0; k < nw; k++) { int a = has_word(v[i].title, w[k], len[k]), b = has_word(v[i].who, w[k], len[k]); hit += a || b; hw += b; }
    score[i] = -2 * (i < n ? i : i - n) + (nw ? 40 * hit / nw : 0) + 2 * (int)strlen(v[i].views);
    if (l->say[0] && marked(v[i].who, l->mark) && (hw || q_own)) score[i] += 1000;               /* "MrBeast in Russian" */
    else if (i >= n) score[i] += !o || (nw && !hit) ? -2000 : q_own ? -60 : 0;
    else if (!o && !l->say[0] && !any_of(d, "ÿ-힣") && !marked(d, SOUTH_ASIA)) score[i] -= 1500;                          /* an English region: no Hindi copies */
    if (atoi(v[i].sec) <= 0) score[i] -= 2500;
  }
  k = by_score(v, score, t, -1400); if (!k) k = t; free(score); return clean_up(v, k);
}
