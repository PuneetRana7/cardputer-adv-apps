// Spanish verb trainer: presente, pretérito indefinido and futuro simple of common verbs.
// Regular verbs are built by rule; irregular ones list the six forms (yo tú él nosotros vosotros ellos) or a future stem.
#pragma once
#include <stdio.h>
#include <string.h>
#include "srs.h"

namespace st {

struct Verb { const char* inf; const char* ru; const char* pres; const char* pret; const char* fut; };
enum Tense { T_PRES = 0, T_PRET = 1, T_FUT = 2 };

static const Verb VERBS[] = {
  {"ser", "быть", "soy eres es somos sois son", "fui fuiste fue fuimos fuisteis fueron", nullptr},
  {"estar", "находиться", "estoy estás está estamos estáis están", "estuve estuviste estuvo estuvimos estuvisteis estuvieron", nullptr},
  {"tener", "иметь", "tengo tienes tiene tenemos tenéis tienen", "tuve tuviste tuvo tuvimos tuvisteis tuvieron", "tendr"},
  {"hacer", "делать", "hago haces hace hacemos hacéis hacen", "hice hiciste hizo hicimos hicisteis hicieron", "har"},
  {"ir", "идти, ехать", "voy vas va vamos vais van", "fui fuiste fue fuimos fuisteis fueron", nullptr},
  {"poder", "мочь", "puedo puedes puede podemos podéis pueden", "pude pudiste pudo pudimos pudisteis pudieron", "podr"},
  {"decir", "сказать", "digo dices dice decimos decís dicen", "dije dijiste dijo dijimos dijisteis dijeron", "dir"},
  {"ver", "видеть", "veo ves ve vemos veis ven", "vi viste vio vimos visteis vieron", nullptr},
  {"dar", "давать", "doy das da damos dais dan", "di diste dio dimos disteis dieron", nullptr},
  {"saber", "знать", "sé sabes sabe sabemos sabéis saben", "supe supiste supo supimos supisteis supieron", "sabr"},
  {"querer", "хотеть", "quiero quieres quiere queremos queréis quieren", "quise quisiste quiso quisimos quisisteis quisieron", "querr"},
  {"poner", "класть", "pongo pones pone ponemos ponéis ponen", "puse pusiste puso pusimos pusisteis pusieron", "pondr"},
  {"venir", "приходить", "vengo vienes viene venimos venís vienen", "vine viniste vino vinimos vinisteis vinieron", "vendr"},
  {"salir", "выходить", "salgo sales sale salimos salís salen", nullptr, "saldr"},
  {"hablar", "говорить", nullptr, nullptr, nullptr},
  {"comer", "есть", nullptr, nullptr, nullptr},
  {"vivir", "жить", nullptr, nullptr, nullptr},
  {"trabajar", "работать", nullptr, nullptr, nullptr},
  {"estudiar", "учиться", nullptr, nullptr, nullptr},
  {"beber", "пить", nullptr, nullptr, nullptr},
  {"comprar", "покупать", nullptr, nullptr, nullptr},
  {"vender", "продавать", nullptr, nullptr, nullptr},
  {"aprender", "учить", nullptr, nullptr, nullptr},
  {"escribir", "писать", nullptr, nullptr, nullptr},
  {"abrir", "открывать", nullptr, nullptr, nullptr},
  {"recibir", "получать", nullptr, nullptr, nullptr},
  {"cantar", "петь", nullptr, nullptr, nullptr},
  {"bailar", "танцевать", nullptr, nullptr, nullptr},
  {"viajar", "путешествовать", nullptr, nullptr, nullptr},
  {"mirar", "смотреть", nullptr, nullptr, nullptr},
  {"tomar", "брать", nullptr, nullptr, nullptr},
  {"llevar", "нести", nullptr, nullptr, nullptr},
  {"llamar", "звать", nullptr, nullptr, nullptr},
  {"correr", "бежать", nullptr, nullptr, nullptr},
  {"ayudar", "помогать", nullptr, nullptr, nullptr},
  {"esperar", "ждать", nullptr, nullptr, nullptr},
  {"entrar", "входить", nullptr, nullptr, nullptr},
  {"escuchar", "слушать", nullptr, nullptr, nullptr},
  {"deber", "быть должным", nullptr, nullptr, nullptr},
  {"pensar", "думать", "pienso piensas piensa pensamos pensáis piensan", nullptr, nullptr},
  {"volver", "возвращаться", "vuelvo vuelves vuelve volvemos volvéis vuelven", nullptr, nullptr},
  {"encontrar", "находить", "encuentro encuentras encuentra encontramos encontráis encuentran", nullptr, nullptr},
  {"contar", "считать", "cuento cuentas cuenta contamos contáis cuentan", nullptr, nullptr},
  {"recordar", "помнить", "recuerdo recuerdas recuerda recordamos recordáis recuerdan", nullptr, nullptr},
  {"perder", "терять", "pierdo pierdes pierde perdemos perdéis pierden", nullptr, nullptr},
  {"entender", "понимать", "entiendo entiendes entiende entendemos entendéis entienden", nullptr, nullptr},
  {"cerrar", "закрывать", "cierro cierras cierra cerramos cerráis cierran", nullptr, nullptr},
  {"mover", "двигать", "muevo mueves mueve movemos movéis mueven", nullptr, nullptr},
  {"conocer", "знать (быть знакомым)", "conozco conoces conoce conocemos conocéis conocen", nullptr, nullptr},
  {"parecer", "казаться", "parezco pareces parece parecemos parecéis parecen", nullptr, nullptr},
  {"conducir", "водить", "conduzco conduces conduce conducimos conducís conducen", "conduje condujiste condujo condujimos condujisteis condujeron", nullptr},
  {"traer", "приносить", "traigo traes trae traemos traéis traen", "traje trajiste trajo trajimos trajisteis trajeron", nullptr},
  {"oír", "слышать", "oigo oyes oye oímos oís oyen", "oí oíste oyó oímos oísteis oyeron", "oir"},
  {"caer", "падать", "caigo caes cae caemos caéis caen", "caí caíste cayó caímos caísteis cayeron", nullptr},
  {"leer", "читать", nullptr, "leí leíste leyó leímos leísteis leyeron", nullptr},
  {"creer", "верить", nullptr, "creí creíste creyó creímos creísteis creyeron", nullptr},
  {"construir", "строить", "construyo construyes construye construimos construís construyen", "construí construiste construyó construimos construisteis construyeron", nullptr},
  {"seguir", "следовать", "sigo sigues sigue seguimos seguís siguen", "seguí seguiste siguió seguimos seguisteis siguieron", nullptr},
  {"pedir", "просить", "pido pides pide pedimos pedís piden", "pedí pediste pidió pedimos pedisteis pidieron", nullptr},
  {"sentir", "чувствовать", "siento sientes siente sentimos sentís sienten", "sentí sentiste sintió sentimos sentisteis sintieron", nullptr},
  {"preferir", "предпочитать", "prefiero prefieres prefiere preferimos preferís prefieren", "preferí preferiste prefirió preferimos preferisteis prefirieron", nullptr},
  {"dormir", "спать", "duermo duermes duerme dormimos dormís duermen", "dormí dormiste durmió dormimos dormisteis durmieron", nullptr},
  {"morir", "умирать", "muero mueres muere morimos morís mueren", "morí moriste murió morimos moristeis murieron", nullptr},
  {"jugar", "играть", "juego juegas juega jugamos jugáis juegan", "jugué jugaste jugó jugamos jugasteis jugaron", nullptr},
  {"llegar", "прибывать", nullptr, "llegué llegaste llegó llegamos llegasteis llegaron", nullptr},
  {"buscar", "искать", nullptr, "busqué buscaste buscó buscamos buscasteis buscaron", nullptr},
  {"pagar", "платить", nullptr, "pagué pagaste pagó pagamos pagasteis pagaron", nullptr},
  {"tocar", "трогать, играть", nullptr, "toqué tocaste tocó tocamos tocasteis tocaron", nullptr},
  {"empezar", "начинать", "empiezo empiezas empieza empezamos empezáis empiezan", "empecé empezaste empezó empezamos empezasteis empezaron", nullptr},
};
static const int N_VERBS = sizeof(VERBS) / sizeof(VERBS[0]);

static const char* const PERSONS[6] = {"yo", "tú", "él/ella", "nosotros", "vosotros", "ellos/ellas"};

// Copy the p-th (0..5) space separated form of a list.
inline bool nthForm(const char* list, int p, char* out, int cap) {
  const char* s = list;
  for (int i = 0; i < p; i++) { s = strchr(s, ' '); if (!s) return false; s++; }
  int n = 0; while (s[n] && s[n] != ' ') n++;
  if (n >= cap) return false;
  memcpy(out, s, n); out[n] = 0; return true;
}

// Writes the conjugated form to out (UTF-8, with accents).
inline void conjugate(const Verb& v, int tense, int person, char* out, int cap) {
  int L = (int)strlen(v.inf);
  char stem[24]; int sl = L - 2; if (sl < 0 || sl > 20) { out[0] = 0; return; }
  // "oír" has a 3-byte-long stem edge: strip the last two bytes of "ar/er/ir" only (the ending is ASCII except í in "oír")
  const char* end = v.inf + L - 2;
  char kind = 'a';
  if (!strcmp(v.inf, "oír")) { kind = 'i'; sl = 1; end = "ír"; }
  else kind = end[0] == 'a' ? 'a' : end[0] == 'e' ? 'e' : 'i';
  memcpy(stem, v.inf, sl); stem[sl] = 0;
  const char* explicitList = tense == T_PRES ? v.pres : tense == T_PRET ? v.pret : nullptr;
  if (explicitList) { if (!nthForm(explicitList, person, out, cap)) out[0] = 0; return; }
  static const char* const PRES_AR[6] = {"o", "as", "a", "amos", "áis", "an"};
  static const char* const PRES_ER[6] = {"o", "es", "e", "emos", "éis", "en"};
  static const char* const PRES_IR[6] = {"o", "es", "e", "imos", "ís", "en"};
  static const char* const PRET_AR[6] = {"é", "aste", "ó", "amos", "asteis", "aron"};
  static const char* const PRET_ER[6] = {"í", "iste", "ió", "imos", "isteis", "ieron"};
  static const char* const FUT[6] = {"é", "ás", "á", "emos", "éis", "án"};
  if (tense == T_FUT) { snprintf(out, cap, "%s%s", v.fut ? v.fut : v.inf, FUT[person]); return; }
  const char* e = tense == T_PRES ? (kind == 'a' ? PRES_AR : kind == 'e' ? PRES_ER : PRES_IR)[person]
                                  : (kind == 'a' ? PRET_AR : PRET_ER)[person];
  snprintf(out, cap, "%s%s", stem, e);
}

struct VerbQuiz {
  int verb = 0, tense = 0, person = 0;
  int tenseFilter = -1;               // -1 all
  char answer[32] = {0};
  char typed[32] = {0}; int typedLen = 0;
  bool shown = false, lastRight = false;
  int asked = 0, rightN = 0;
  void next(Rng& r) {
    int prevV = verb;
    do verb = r.below(N_VERBS); while (verb == prevV && N_VERBS > 1);
    tense = tenseFilter >= 0 ? tenseFilter : r.below(3);
    person = r.below(6);
    conjugate(VERBS[verb], tense, person, answer, sizeof answer);
    typedLen = 0; typed[0] = 0; shown = false;
  }
  void typeChar(char c) { if (!shown && typedLen < (int)sizeof typed - 1) { typed[typedLen++] = c; typed[typedLen] = 0; } }
  void backspace() { if (!shown && typedLen > 0) typed[--typedLen] = 0; }
  bool submit() {
    if (shown || !typedLen) return false;
    lastRight = sameAnswer(typed, answer); shown = true; asked++; if (lastRight) rightN++;
    return lastRight;
  }
};

}  // namespace st
