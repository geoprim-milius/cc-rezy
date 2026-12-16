# Řezy – plugin do CloudCompare

Řezy mračnem bodů a kreslení 2D výkresu nad nimi, výstup do MicroStation V7 (.dgn).
Postaveno na CloudCompare 2.13.2.

## Stažení
Záložka **Actions** → poslední zelený běh *Sestavení pro Windows* → dole **Artifacts** → `CloudCompare-Rezy`.
Rozbalte zip do nové složky a spusťte `CloudCompare.exe`.

## Začátek
1. Otevřete mračno (LAS), vyberte ho v seznamu a zvolte *Plugins → Řezy*.
2. Vpravo se otevře panel **Řezy**, nahoře přibude **pás karet** (popis nástroje se ukáže po najetí myší).
3. Řez se nastaví 1 m nad odhadnutou podlahu. **Posuvník** pod údajem nebo **PgUp / PgDn** posouvá řez, **Ctrl + kolečko** mění tloušťku.

## Panel Řezy
- seznam **Pohled**: půdorysy pater / svislé řezy / pohledy (koš = smazat)
- šipky a velký údaj: výška řezu nad ±0,000 (v řezu posun roviny)
- posuvník polohy řezu přes celé mračno (po 1 cm)
- **Tloušťka**: posuvník, − / +, předvolby 2 / 5 / 10 / 20 / 50 cm; v půdorysu napůl dolů a nahoru od výšky řezu, ve svislém řezu od roviny jen ve směru šipek (na straně pozorovatele 2 cm), takže silnější řez ukáže, co je za rovinou; čáry z mračna se dál hledají v plátu kolem roviny
- **Hloubka** (jen u pohledu): jak daleko za rovinou je mračno vidět
- ±0,000 = výška podlahy 1. patra (ikona = odhad z mračna)
- **Podlaha patra** (jen vyšší patra): výšky v patře se počítají od ní, ve 3D na ní leží kresba
- **Reference**: jiné patro šedě pod kresbou (kontrola, zda jsou zdi nad sebou), *barva* = barevně podle hladin, *uchopit* = uchopovat i na jeho čáry
- **Informace** (Kreslení → Hladina): klik na prvek → okno s hladinou (F-klávesa, DGN hladina, barva, tloušťka, styl), typem, plná/zakrytá, délkou a souřadnicemi bodů, u textu obsah a výška písma; okno zůstane otevřené a přepíše se dalším klikem.
- **Zobrazení hladin…** (Kreslení → Hladina): zaškrtávací seznam hladin – vypnutá hladina se nekreslí ve výkresech, 3D náhledu ani referencích, nevedou z ní vodicí čáry a nejde na ni uchopit; do DGN se ukládají všechny hladiny
- **Reference v pohledu / řezu**: vybraný půdorys se ukáže pod pohledem jako na výkrese – vodorovně sedí přesně na pohled, strana k pozorovateli (líc) je nahoře. *Půdorys v pohledu*: výška líce v m od ±0,000 (posun nahoru/dolů přes pohled), *barva* = barevně podle hladin (jinak šedě), *vodicí čáry* = svislé čáry z rohů zdí, ostění oken a lomů na straně k pozorovateli nahoru přes pohled (vnitřní příčky ne). Se zaškrtnutým *uchopit* se dá uchopit na půdorys i vodicí čáry. Reference se pamatuje pro každý výkres zvlášť.
- V řezu je v promítnutém půdorysu **oranžově čárkovaně čára řezu**, část před ní (odříznutá) je tlumeně; vodicí čáry začínají v bodě půdorysu, ze kterého vedou.
- **Hladiny…** (vedle vodicích čar): zaškrtávací seznam hladin, ze kterých vedou vodicí čáry – svislé z půdorysu i vodorovné z Ref. pohledu (fasády). Odškrtnutá hladina (např. KOMUNIKACE – schody) se dál kreslí, jen z ní nevedou vodicí čáry; zdi dál zakrývají. Výchozí je odškrtnutá PREKLADY (čáry Vp, překlady); z odkazové čáry trámu vodicí čáry nevedou nikdy.
- **Místnosti: podlahy a stropy z popisů místností** (zaškrtávátko v řezu / pohledu): čárkovaně podlaha (zeleně, s číslem místnosti) a strop = podlaha + světlá výška (oranžově) v místnostech, které řez protíná – ze všech pater. Jen popisy místností vytvořené od v1.37 (ukládají obrys, podlahu a světlou výšku); bez výšek se místnost vynechá, bez světlé výšky jen podlaha. Uchopit jde, převzít přes *Převzít z reference* (do aktuální hladiny).
- **Parapety, nadpraží a překlady** (zaškrtávátko pod Místnostmi, jen v řezu): překlad = krátká čára 30 cm (hnědě) u textu „Vp=…“ ve výšce spodní hrany překladu, když řez vede do 0,6 m od textu; dále čárkovaně parapet (modře) a nadpraží (fialově) oken a dveří, kterými řez prochází – napříč otvorem krátká čára přes zeď, řez podél zdi přes celou šířku otvoru; popisek nad nadpražím. Výšky se ukládají při zadání okna / dveří (změření v pomocném řezu) – jen otvory zadané od v1.54. Kontrola, že řezy sedí s půdorysy; uchopit a převzít jako podlahy místností.
- **Hloubka vodicích** (posuvník 0,1–20 m, tlačítky −/+ až 500 m; totéž u pásu *Vodicí z ref.* – posuvník 0–10 m, +/− dál). Zaškrtávátko **jen místnost**: zapnuto = pohled zastaví první zeď (jen místnost, kterou řez prochází), vypnuto = vodicí čáry i z místností za zdmi (omezí jen hloubka).
- **Hloubka vodicích – posuvník**: jak daleko za rovinou řezu / pohledu se berou rohy a ostění pro vodicí čáry *viditelné*; se zapnutou *barva* mají vodicí čáry barvu hladiny, ze které vedou.
- **Vodicí čáry z půdorysu** (pole vedle *barva*): *viditelné* = rohy, ostění a lomy za rovinou, které jsou vidět ve směru pohledu (zakrývají jen plné čáry hladiny ZDI – ostatní čáry jsou vidět, ale pohled nezastaví, takže se vytáhnou i dveře v protější zdi za nábytkem či podlahovou čarou); na vodicí čáře jde trasováním získat bod kdekoli (podržet kurzor → zelený křížek); *průsečíky* = kde rovina řezu protíná čáry půdorysu (zdi v řezu); *obojí*; nebo bez.
- **Ref. pohledu** (jen v řezu / pohledu): jiný pohled nebo řez jako reference. V pohledu (a u řezu z řezu) se ukáže **vedle** – stejné výšky, vodorovné vodicí čáry z jeho vrcholů (střecha, římsy…), posun do strany polem vedle (bez omezení – i záporně, přes pohled a za něj); strana: *auto* = na stranu společného rohu obou výkresů, *vpravo* / *vlevo* ručně (např. pohled z druhé strany). Řádek *Vodicí z ref.*: *vodorovné* zapne/vypne vodorovné čáry, posuvník = pás od společného kraje reference (0–10 m), ze kterého se vedou (jen k aktuálnímu výkresu). V řezu z pohledu se pohled **promítne** do roviny řezu – část, kterou řez vidí (za rovinou, do první zdi půdorysu – vyberte i Referenci půdorysu), jasně, zbytek (před řezem / za zdí) tlumeně, aby šel také převzít; natočená fasáda se ukáže zkreslená. Nástrojem **Převzít z reference** (Řezy a pohledy → Pohled) vyberete čáry reference jako ve Výběru (klik, Ctrl+klik, okno tažením zleva = uvnitř, zprava = křížem) a **Enter** je zkopíruje do výkresu na stejné místo ve stejné hladině; pravé = zrušit výběr.
- Klávesy v řezu / pohledu: **N** = svislé vodicí čáry z půdorysu zap/vyp, **M** = vodorovné vodicí čáry z reference zap/vyp.

## Pás karet
Karty **Kreslení** (kreslení, úpravy, hladiny, pomůcky vč. pomocného řezu, změřené body, kóty délkové i výškové), **Řezy a pohledy** (řezy, pohledy, patra, zobrazení), **Výstup**; vlevo tlačítko **Kreslit**
(zapnout/vypnout kreslení – zapne se samo i výběrem nástroje). U tlačítek je drobně klávesa (Q, 3·1 = 3 a pak 1 …).
Dvojklik na kartu pás sbalí / rozbalí.

- **Řezy a pohledy → Zobrazení → Vzhled**: *Světlý (původní)*, *AutoCAD tmavý*, *Geoprim* – přebarví celý CloudCompare.
- **Řezy a pohledy → Zobrazení → Pozadí kresby**: *Tmavé / Světlé / Šedé* – výchozí je **Šedé** (RGB 190, nesvítí jako světlé a tmavé mračno je na něm vidět); odstín šedé nastaví posuvník *šedá* (vlevo tmavší, vpravo světlejší, použije se po puštění). Šedé zůstává i při změně vzhledu.
- **Řezy a pohledy → Zobrazení → Zakryté čáry**: *jemné / střední / hrubé čárky* – délka čárek zakrytých čar na obrazovce (výchozí jemné; dřív bylo hrubé). Do DGN se nepřenáší, tam platí styl čáry z hladiny.
- **Řezy a pohledy → Zobrazení → Pracovní režim**: schová lišty a panely CloudCompare (DB Tree, vlastnosti, konzole); znovu kliknout = vrátit. Pamatuje si to i po dalším spuštění; při zavření CloudCompare se rozložení vrátí, aby se po novém spuštění (před spuštěním Řezů) lišty a panely neztratily. Když po vypnutí není vidět žádná lišta, ukážou se všechny lišty i panely. Záchrana ručně: pravým tlačítkem na titulek panelu (např. Console) → zaškrtnout DB Tree, Properties, lišty.
- **Řezy a pohledy / Patra → Přejmenovat**: přejmenuje aktivní patro (i v názvu souboru) nebo řez/pohled.
- **Patra → ±0 z mračna**: odhad výšky podlahy 1. patra.
- **Výstup → Otevřít**: otevřít mračno nebo uloženou práci (.bin).

## Nástroje
| Ikona | Nástroj | Klávesa | Postup |
|---|---|---|---|
| tužka | Kreslit (zap/vyp) | | |
| šipka | Výběr | 1 | klik = vybrat, Ctrl+klik = přidat/ubrat, okno tažením (zleva = jen uvnitř, zprava = i křížem; texty a kóty podle celého obrysu písmen), Ctrl+A = vše; prvky přes sebe: po kliku pravé tlačítko přepíná na další prvek v místě kliku, po posledním výběr zruší; modré úchopy na koncích = přesun konce; s výběrem Del/8 smaže, 3→1/3→2 kopie/přesun celého výběru, F1–F7 / hladina a Z změní hladinu / zakrytí; seznam hladin ukazuje hladinu výběru (prázdný = výběr z více hladin) |
| čára | Čára | Q | body, pravé kliknutí ukončí; **Enter bez čísla = další úsek kolmo na předchozí** (jen ten jeden úsek, pro další kolmici zase Enter) |
| oblouk | Oblouk | E | tři body podle metody v pásu: *začátek–střed–konec* (střed = bod uprostřed oblouku, oblouk jde přes všechny tři body), *začátek–konec–střed* (třetí bod uprostřed oblouku), *střed kružnice* (začátek–střed kružnice–konec, směr podle pohybu myši); do DGN jako skutečný oblouk; lze vybrat, přesunout, kopírovat, otočit, smazat, změnit hladinu a upravit po kružnici: **Rozdělit** (2 body = smazat část, stejný bod = rozdělit), **Prodloužit/zkrátit** (konec ke kurzoru nebo zadaná délka po oblouku), **Oříznout k prvku** (oblouk jako hranice i jako ořezávaný prvek), **Rozdělit čarou**, **Rovnoběžně** (soustředný oblouk), **Upravit prvek** / úchop (konec po kružnici). Roh a vložit/smazat vrchol oblouk neberou |
| čára s body | Čára z mračna | V | klik k bodům řezu (na líc zdi) → čára proložená body (náhled modře); klik na ni nebo Enter = potvrdit, klik jinam = potvrdit a hned další, pravé = zahodit. Oba konce se napojí v rohu na okolní nakreslené čáry v libovolném pořadí (L roh = obě čáry do průsečíku, T = nová čára k čáře), téměř kolmá se srovná na 90°. *Mezera* = kolik bodů smí chybět (dveře/okna = konec čáry), *tol.* = rozptyl líce, *roh do* = jak daleko od konce čáry smí být průsečík, aby se konec napojil do rohu (výchozí 5 cm; dál čára končí, kde končí body) |
| čára s body | Místnost | | klik dovnitř místnosti (dál od zdi) → obrys se spočítá dvěma metodami (paprsky z kliknutí a „rozlití“ volné plochy ke zdem); hrany šikmé o víc než 5° od hlavního směru místnosti se zahodí (kromě dlouhé šikmé zdi celou délkou na bodech), ústupky a výklenky se kreslí, rohy průsečíkem, osamělé kousky v šumu pryč. Potvrzuje se ve 2 fázích: **1** hrany, na kterých se obě metody shodují, **2** hrany jen jedné metody ležící na bodech. Enter nebo klik do místnosti = potvrdit fázi, pravé = přeskočit ji, klik do jiné místnosti = další místnost |
| čára s body | Hromadně | | celý plátek → přímé úseky delší než *min.* s rohy a krátkými hranami ústupků; už nakreslené čáry se vynechají. Potvrzuje se ve 3 fázích podle jistoty: **1** jisté (uzavřené obrysy místností z čistých líců), **2** navazující čáry s volným koncem, **3** nejisté (svazky rovnoběžných čar, osamělé čáry, zašuměná místa – většinou lepší přeskočit a dokreslit ručně). Aktuální fáze je výrazná, další tlumené. Enter nebo klik = potvrdit fázi, pravé = přeskočit ji, Esc = konec |
| kříž šipek | Přesun | 3 → 2 | čára → výchozí bod → cíl (nebo vzdálenost) |
| dva obdélníky | Otočit | 3 → 4 | prvek (nebo výběr) → střed otáčení → výchozí směr → cílový směr; náhled během otáčení; čáry, oblouky i texty (text se natočí, u výškové kóty se jen posune hrot) |
| dvě čáry | Kopie | 3 → 1 | čára → výchozí bod → cíle |
| rovnoběžky | Rovnoběžně | 3 → 9 | čára → strana; vzdálenost z pole vedle nebo napsat + Enter; **nová čára dostane hladinu a zakrytí nastavené v panelu** (ne podle kopírované čáry) |
| čára s úchopem | Upravit prvek | 7 → 1 | klik u konce čáry (chytí bližší konec), pak nové místo nebo délka; mění jen tu jednu čáru |
| přerušená čára | Rozdělit | 7 → 2 | 2 body na čáře → část mezi nimi se smaže; stejný bod 2× = jen rozdělit |
| prodloužení | Prodloužit/zkrátit | 7 → 3 | klik u konce → nový konec nebo celková délka |
| roh | Roh | 7 → 4 | dvě čáry do průsečíku (klik na části, které zůstanou) |
| hranice | Oříznout k prvku | 7 → 5 | hraniční čára, pak čáry k oříznutí / prodloužení (klik na část, která zůstane) |
| vrchol + | Vložit vrchol | 7 → 7 | klik na čáru, pak umístit nový vrchol (čára se zlomí) |
| vrchol × | Smazat vrchol | 7 → 8 | klik na spoj dvou čar → jedna rovná čára |
| ⟶│ | Prodloužit k čáře | 7 → 9 | víc čar najednou: vyberte čáry (klik přidá / odebere, okno tažením, nebo předem ve Výběru), Enter nebo pravé = hotovo, klik na cílovou čáru → každé čáře se konec bližší cílové čáře posune na průsečík s ní (prodlouží i zkrátí; cílová čára se bere jako nekonečná, může to být i oblouk). Lomená čára – jen krajní úsek. Přeskočí rovnoběžné, oblouky a uzavřené čáry. Jeden krok Zpět. Pravé u cílové čáry = zpět k výběru. (od v1.58) |
| čáry s oranžovou | Rozdělit čarou | 7 → 6 | řezná čára 2 body → všechny čáry, které protne, se v průsečíku rozdělí (nic se nemaže); řezná čára a průsečíky se ukazují oranžově, počet v nápovědě; jeden krok Zpět |
| křížek | Mazat | 8 / Del | klik na čáru (s výběrem smaže hned výběr) |
| metr | Měřit | D | dva body → délka, vodorovně/výškově (ΔX/ΔY), úhel; ve výkresu kóta s patkami a délkou (i během měření) – délka kousek vedle čáry, ne přes ni |
| A | Vložit text | A → A | klik = levý dolní roh, napsat (např. naměřenou výšku); přesun (3·2) a kopie (3·1) – stačí kliknout na písmena, posouvaný text je vidět u kurzoru; mazání jako u čar; do DGN na hladinu z okna Uložit |
| A | Upravit text | A → B | klik na text → změnit jeho obsah |
| kačena | Kóta výšková (Kreslení → Kóty) | J·J | jen v řezu a pohledu: 1. klik = bod, odkud se bere výška (uchopí se na čáry a body), 2. klik = kam kótu umístit – **jen vodorovně**, výška zůstává (polička na stranu od bodu). Zápis v pásu: *Bpv* (394.410), *místní* k ±0,000 z panelu (+3.320 / ±0.000 / -0.450), *oboje* (místní nad poličkou, Bpv pod ní); **zaokrouhleno na cm**, 3 desetinná místa. Písmo vždy 0,18 m (šířka 0,09 m), velikost značky podle měřítka (pole *1 :*, výchozí 1:70). Přesun / kopie jen vodorovně. Do DGN čáry + text, hladina 16 a barva 135 (okno Uložit) |
| kóta | Kóta délková (Kreslení → Kóty) | J | v půdorysu i řezu/pohledu: 1. bod, 2. bod, klik = poloha kótovací čáry → kóta v mm; **každý další klik = další úsek řetězu** na stejné kótovací čáře, pravé = konec. Směr: *zarovnaná* (podle bodů) / *vodorovně* / *svisle* (na obrazovce). Zaokrouhlení *po 1 mm / 5 mm / 1 cm* (výchozí 1 cm), výpis v mm. Text romans stejně velký jako popisy otvorů a překladů, nad kótovací čarou na střed (svislá kóta čte zdola nahoru, vlevo od čáry); když se nevejde, dá se za zarážku. *Text ručně*: po každém bodu klik = poloha textu podél čáry (pravé = automaticky). Zarážky šikmé 45°, vynášecí čáry přesahují. Po 1. bodu (i u dalších bodů řetězu) vedou z bodu svislá a vodorovná pomocná čára (trasování, Ortho). Na hotové kóty jde uchopit (konec kótovací čáry, kótovací a vynášecí čára) – navázat se stejným odsazením. Při tažení se ve výkresu ukazuje délka jako u Měřit (žlutý popisek „3,871 m“). Přesun, kopie, otočení i mazání jako jeden prvek; **Upravit prvek (7·1)** nebo úchop ve Výběru = přesun jednoho kótovaného bodu, druhý bod i kótovací čára zůstávají a hodnota se přepočítá (zarovnaná kóta se natočí podle nových bodů). Do DGN čáry + text v hladině kót (16, barva 135 – okno Uložit) |
| šipka zpět | Zpět | Ctrl+Z | |
| pravý úhel | Orto | F8 | podle natočení pohledu; přepínač ve spodní liště |
| zelený kříž | Trasování | F11 | podržte kurzor na konci/středu čáry → bod se „získá“ (zelené +); pomocné čáry vodorovně/svisle od získaných bodů i od posledního bodu, **v prodloužení čáry**, na jejímž konci/středu je získaný bod, a **šikmo přes poslední dva získané body**; uchopí se na ně, na jejich průsečíky i na průsečík s čarou; funguje i s Ortho a s kolmicí (Enter); napsané číslo = vzdálenost od získaného bodu |
| magnet | Přichytávání | F9, W | **spodní lišta (stavový řádek CloudCompare) při kreslení, ikony vedle sebe jako v AutoCADu**: magnet = přichytávání kurzoru zap / vyp (F9), dál jednotlivé druhy (Konce, Středy, Průsečíky, Na čáře – W, Změřené body, Kóty, Reference, Vodicí čáry, Úrovně místností), pak Ortho (F8) a Trasování (F11); pamatuje se. Trasování se přichytáváním neomezuje – body jde získávat ze všeho |
| čárkovaná | Zakrytá čára | Z | s výběrem změní vybrané |
| hladina | ZDI / ZDI_SLABE / PREKLADY / OKNA / HRANA_NAD_ŘEZEM / DVERE / KOMUNIKACE (+ vlastní) | F1–F7 | klávesa je vidět i v poli hladiny; F1 ZDI, F2 ZDI_SLABE, F3 PREKLADY, F4 OKNA, F5 HRANA_NAD_ŘEZEM, F6 DVERE, F7 KOMUNIKACE (podle názvu hladiny; když hladina s tím názvem není, pak podle pořadí). Výchozí podle zakládacího seedu pudorys_v7.dgn (hladiny 2 / 6 / 5 / 7 / 4 / 3 / 10); hladiny jde přidávat, mazat a řadit v *Hladiny a barvy…*; zakrytá čára Z |
| otočení | Natočit pohled | | 2 body: směr 1. → 2. bod bude vodorovně doprava |
| S se šipkou | Sever nahoru | | |
| dvě patra + | Nové patro | | samostatný půdorys; podlaha se odhadne z mračna, předchozí patro se zapne jako reference |
| značka řezu | Nový svislý řez | | 2 body v půdorysu, pak klik na stranu, kam se díváte (šipky) |
| pravítko | Pomocný řez | C | 2 body v půdorysu a strana → okno 3D náhledu se přepne do řezu jen pro měření (nic se neukládá); dokud je okno pomocného řezu otevřené, je jeho rovina v 3D náhledu vidět fialově (obdélník od podlahy ke stropu a stopa ve výšce řezu); čára a šipky pomocného řezu zůstanou fialově v půdorysu – zruší je pravé tlačítko, když nástroj zrovna nic nedělá. Tloušťka (hloubka) začíná podle panelu, v okně ji mění **−/+** vedle posuvníku Hloubka (krok 5 cm do 0,5 m, nad 10 cm; 1 cm až 5 m). Text zapsaný do půdorysu je vždy čitelný podle natočení půdorysu (zleva doprava, svislý zdola nahoru). **Patra** (sloupec pod tlačítky zápisu): zaškrtnuté patro = barevná čára ve výšce podlahy patra (přízemí ±0,000; barva podle zaškrtávátka, zelená zůstává pro Def. podlahy), volba se pamatuje. **místnosti** (nad patry, výchozí zapnuto): podlaha (zeleně) a strop (oranžově) místností s popisem, které pomocný řez protíná – i různé úrovně podlah v jednom patře. **Přichytávání**: klik do ~8 px od čáry podlahy / stropu (místnosti, patra, Def. podlahy) se přichytí přesně na její výšku (nitkový kříž zezelená), **Shift** = bez přichycení. **editace**: po Enter vyskočí okno s naměřeným textem, jde upravit a Enter ho zapíše (uložená výška pro řezy se přepočte podle upraveného čísla); Esc = nezapsat (měření zůstane); bez zaškrtnutí se zapisuje rovnou jako dřív |
| dveře | Dveře | G | v půdorysu: 1. klik = závěs (konec otvoru), 2. klik = druhý konec otvoru (kde dosedne oblouk), 3. klik = strana otevírání → křídlo kolmo na otvor a plný oblouk (hladina DVERE) a kóta (POP_DVERE): čára středem otvoru délky křídla, na druhou stranu čárka 10 cm, nahoře šířka otvoru v mm (zaokrouhleno na cm). Pak vyskočí pomocný řez kolmo přes otvor v režimu Výška – změřte výšku otvoru a Enter → výška (mm, na cm) se zapíše pod šířku. **Dveře čekají na výšku, dokud je neukončíte pravým tlačítkem**: **C** = nový pomocný řez pro tytéž dveře (2 body a strana, Enter = kolmo přes střed), nové zapsání přepíše předchozí výšku |
| okno | Okno | F | v půdorysu: 1. a 2. klik = konce okenního otvoru, 3. klik = strana kóty (do místnosti) → kóta (POP_DVERE) jako u dveří: čára středem otvoru délky otvoru, čárka 10 cm na druhou stranu, nahoře délka otvoru v mm (na cm). Pak se sám spustí nástroj **Pomocný řez** (stejné trasování, Ortho, přichytávání, šipky): 2 body a strana pohledu; Enter = automaticky kolmo přes střed okna, pravé = zpět o krok, Esc / pravé u 1. bodu = bez řezu; po zadání zpět do Okna → pomocný řez v režimu Okno – změřte okno (podlaha, parapet, nadpraží) a Enter → `výška(parapet)` se zapíše pod délku. **Okno čeká na výšku, dokud ho neukončíte pravým tlačítkem**: **C** = nový pomocný řez pro totéž okno (např. když není vidět podlaha), nové zapsání přepíše předchozí výšku; Esc v pomocném řezu okno neukončí |
| popis | Popis místnosti | H | klikejte body obrysu místnosti (pravé = zpět o bod), klik na první bod nebo Enter = uzavřít → výměra polygonu; pak se sám spustí nástroj **Pomocný řez** (stejné trasování, Ortho, přichytávání, šipky; obrys zůstává vidět): 2 body a strana pohledu; Enter = automaticky vodorovně přes těžiště obrysu, pravé = zpět o krok, Esc / pravé u 1. bodu = bez řezu; po zadání zpět do Popisu místnosti (dokud místnost neukončíte pravým tlačítkem, **C** = nový pomocný řez pro tutéž místnost) → pomocný řez v režimu Strop – klikněte podlahu a strop, Enter → okno: číslo (další se počítá samo), podlaha Bpv nebo místní vůči ±0,000 a světlá výška (m, na cm, 3 desetinná místa), výměra, název, volba „mimo místnost“. Popis (rámeček se dvěma buňkami nad sebou – podlaha a světlá výška, číslo nad ním 2× větší v POP_CISLA_MISTN, pod ním výměra m² a vystředěný název v POP_MISTN) se drží na myši, klik = umístit; **pravé tlačítko při umisťování = přepnout na odkazovou čáru** (když se popis nevejde; s odkazovou čarou pravé = zpět o krok, u kroužku zpět na popis za myší); mimo místnost: kroužek Ø 5 cm, lom odkazové čáry, popis. Velikost podle výšky vložených textů (0,125 m). **Části popisu drží pohromadě** (od v1.56): klik na kteroukoli část vybere celý popis – Přesun, Kopie, Otočení, Smazat pracují s celou tabulkou. **Úprava hotového popisu**: Upravit text (A·B) → klik na popis místnosti → okno popisu předvyplněné; OK = popis se postaví znovu na stejném místě (jeden krok Zpět) a uloží se i podlaha a světlá výška pro čáry v řezech a v pomocném řezu. Podlaha zadaná jako místní (vůči ±0,000) se pro řezy přepočte na Bpv. (Popisy z dřívějších verzí tyto vazby nemají – kvůli úpravě je udělejte znovu.) |
| křížky 1 2 | Změřené body | | načíst seznam (číslo Y X [Z] [kód], S-JTSK), zobrazit/skrýt body (i uchopování; klávesa **B**), kódy |
| dům | Nový pohled (fasáda) | | rovina před objektem: 2 body, pak strana pohledu; vidět je vše za rovinou do *Hloubky* |
| kostka | 3D náhled | | výchozí šikmý pohled kolem středu okna (zároveň „reset“ 3D náhledu) |
| špendlík | Špendlík | prostřední klik | klik na místo ve výkresu → 3D náhled se tam posune a ukáže červený špendlík; **natočení, přiblížení, perspektiva a nastavení posuvníků zůstanou**. Skrýt: ve 3D náhledu zaškrtávátko *špendlík*, ve výkresu *Zobrazit špendlík* (Kreslení → Změřené body). V půdorysu jde jehla přes celou výšku ořezu, v řezu/pohledu ukazuje přesně na místo |
| výška | Výška bodu | | přepínač (Kreslení → Kóty): u kurzoru se po chvilce klidu ukáže výška bodu mračna pod ním `+0,083 (268,000)` = vůči ±0,000 a Bpv – v půdorysu, řezu/pohledu (bod nejblíž k oku v ořezu) i ve 3D náhledu a pomocném řezu |
| složka | Uložit rozdělanou práci | | projekt CloudCompare (.bin): mračno, kresba, řezy, patra, body, nastavení panelu i pohled |
| disketa | Uložit V7 | | seed, hladiny, umístění řezů, výšky |

**Značky řezů v půdorysech**: každý řez a pohled má ve všech půdorysech na koncích značky – čára 1,05 m ven, trojúhelník s vrcholem ve směru pohledu; u řezu písmena A / A', B / B' … (podle čísla řezu), u pohledu jeho název (např. Pohled 1) u obou šipek. Posunou se s řezem, zmizí s ním; do DGN hladina 27 REZ_CARA (barva 100) a 28 REZ (text 0,5 m).
**Severka** (Řezy a pohledy → Pohled): značka na kurzoru natočená na skutečný sever, klik = umístit do pohledu / řezu; hladina 14 jako ve vzoru.
**Hladiny TASKA (DGN 25) a TEREN (DGN 24)** – barvy v DGN odhadem, upravíte v *Hladiny a barvy…*.

**Panel nástrojů vlevo** (jako palety v MicroStationu): svislý sloupec vedle panelu CloudCompare s nástroji *Manipulace* (3) a *Úpravy* (7) a vzdáleností rovnoběžky; dá se přetáhnout jinam nebo odpojit. Přepínač *Výška bodu* je ve skupině *Kóty* na kartě **Kreslení** (vedle délkové a výškové kóty; klávesa J = délková, další J = výšková).

**Klávesy jako MicroStation:** horní řada čísel otevírá menu (3 = Manipulace, 7 = Úpravy),
v menu se volí opět číslem horní řady. Funguje podle polohy klávesy, na české klávesnici tedy
+ ě š č ř ž ý á í é. **Vzdálenost** se píše na numerické klávesnici (nebo Shift + horní řada) a Enter.

Esc = zrušit krok, bez rozdělané práce přepne na Výběr. Rychlost zoomu kolečkem: panel *Zoom kolečkem* (1,25× na zub ≈ MicroStation).

Myš: **levé** = bod, **pravé** = reset, **Shift + tažení** nebo **tažení kolečkem** = posun, **kolečko** = zoom k myši,
**prostřední kliknutí** = špendlík – ukázat místo ve 3D náhledu (pohled nechá, jak je). Esc = zrušit (2× = zpět na čáru).
Kurzor je nitkový kříž (na výběr čáry se čtverečkem).

Uchopení: konec (čtverec), průsečík (křížek), střed (trojúhelník), na čáře (kosočtverec).

## 3D náhled

**do roviny** (tlačítko vedle údaje *posun* v řezu / pohledu): vrátí posun roviny na ±0,000 = čára řezu nakreslená v půdorysu (každý řez svoji).

**Zobrazit mračno** (Kreslení → Hladina): body mračna skrýt / ukázat, kresba zůstane (i u velkých mračen s plátkem).
**Hloubka pohledu**: v panelu Řezy posuvník *Hloubka* (0,1–50 m) – menší hloubka = za fasádou neprosvítají místnosti.

Na posuvníku **Výška** jsou oranžové značky podlah pater (podle výkresů; přízemí = ±0,000), po najetí myší název patra a výška podlahy.
Okno se zředěnou kopií mračna a nakreslenými čarami. Nahoře posuvníky **od – do**
(jako Cross Section v CloudCompare): **Šířka**, **Hloubka** (podle natočení pohledu) a **Výška**
v metrech od místa kliknutí; horní jezdec výšky doleva = uříznutá střecha.
*výchozí* = ±1,5 m / ±2 m, *vše* = celé mračno, *body* = zobrazení bodů mračna (vypnout = jen čáry), *měřené body* = změřené body ze souboru (křížek a číslo; body bez výšky na podlaze patra), *špendlík*, *čáry* = zobrazení nakreslených čar,
posuvník *průhlednost* = mračno průhledně („rentgen“), čáry zůstanou plné.
**Posun kresby**: kresba patra leží ve 3D na podlaze patra – posuvníkem ji posunete nahoru/dolů
(např. na překlady). Kresba řezu je v rovině řezu, kresba pohledu na líci objektu (odhad z mračna) –
posuvník ji posouvá do hloubky. Na výkres nemá vliv. Kolečko zoomuje k místu pod myší.
Levé tažení = otáčení, kolečko = zoom.
**Prostřední klik do mračna ve 3D náhledu** = špendlík ve výkresu: okno výkresu se posune, aby místo bylo uprostřed, a ukáže červený špendlík (hledání schodů apod.). Funguje jen na viditelné body (zapnuté *body*). Špendlík zmizí při dalším prostředním kliku do výkresu.

## Změřené body
Soubor „číslo Y X [Z] [kód]“ v S-JTSK (mezery, tabulátory nebo středníky). Body se ukážou v půdorysu
se značkou, číslem a kódem a dá se na ně uchopit. Body s výškou se v řezu (±1 m od roviny)
a v pohledu (do hloubky pohledu) samy sklopí do roviny. Do DGN řezů a pohledů se ukládají jako
malý křížek s číslem na vlastní hladině (okno Uložit, výchozí hladina 16, křížek 4 cm = polovina ramene 0,02 m); do půdorysu ne.
Výšky si v řezech vynesete nástrojem **Kóta** jen tam, kde je potřebujete.
Jednotlivé soubory jdou vypnout zaškrtnutím v seznamu objektů (skupina *Výkres (Řezy)*).
**Odebrat body…**: nabídka načtených souborů (název a počet bodů, při více souborech i *Všechny soubory*) → po potvrzení se celý soubor z výkresu odebere (nejde vrátit Ctrl+Z, jde znovu načíst).
**Výšky bodů** (karta Body): výška pod číslem bodu, *Bpv* nebo *místní* (k ±0,000 z panelu); jde vypnout zvlášť; jen na obrazovce, jen body s výškou.
Barvy značky, čísla, kódu a výšky a tmavý podklad pod textem: *Barvy bodů…*

## Velká mračna (rychlost)
- **Výkres (půdorys, řez, pohled):** u mračna nad 8 milionů bodů se kreslí jen kopie bodů v plátku řezu (s rezervou pár kroků PgUp/PgDn) a velké mračno se skryje – posun a zoom jsou svižné. Při posunu řezu dál, než sahá rezerva, se plátek po chvilce klidu vybere znovu (krátké čekání). V konzoli je vidět „Zobrazen plátek řezu: N bodů“. Velké mračno zůstává v paměti a v seznamu objektů; *Uložit práci* ho uloží jako viditelné.
- **3D náhled a pomocný řez:** neředí – berou všechny body jen z ukazovaného výřezu (posuvníky). Po posunu na jiné místo nebo roztažení posuvníků se výřez vybere znovu. Jen když by výřez měl přes 60 milionů bodů (např. *vše*), zředí se a náhled to napíše.

## Výměna mračna (např. za podrobnější)
Výstup → **Přenést výkres**: celý výkres (čáry, texty, kóty, patra, řezy, pohledy, body ze souboru, nastavení panelu) se přenese z aktuálního mračna na jiné načtené mračno.
1. Uložte práci. 2. Otevřete nové mračno v CloudCompare. 3. V panelu Řezy musí být vybrané staré mračno (s výkresem) → **Přenést výkres** → vyberte nové mračno.
Pokud mají mračna jiný posun souřadnic (Global shift), výkres se přepočítá, aby seděl na stejném místě. Staré mračno se skryje – když vše sedí, zavřete ho a uložte práci.

## Pomocný řez
Natáhněte čáru v půdorysu a klikněte na stranu pohledu. Otevře se samostatné okno (3D náhled zůstane)
s pravoúhlým řezem (tloušťka = posuvník Hloubka). Levé kliknutí 2 body = vodorovně / svisle / šikmo,
u kurzoru výška nad ±0,000 a v Bpv. Pravé tažení = posun, kolečko = zoom.
Okno se otevře přiblížené od podlahy ke stropu (odhad z bodů v řezu). Měření se kreslí jako výšková kóta (svislá kótovací čára s patkami a hodnotou, šikmo kliknuté body nevadí) – v pomocném řezu i v 3D náhledu.

**Zápis výšky do půdorysu**: ve sloupci *Do půdorysu* vpravo od pohledu vyberte tlačítkem druh (Překlad / Strop / Výška / Okno / Podlaha / Trám), změřte a dejte **Enter** (nebo Zapsat).
Bere se svislý rozdíl, zaokrouhlený na cm, zapsaný v mm, jako text podél čáry pomocného řezu **na místo, kde jste klikli odečtení výšky** (poslední klik):
- *Okno*: 3 kliky – podlaha, parapet, horní hrana okna (zobrazí se obě kóty) → `2300(850)` = výška okna nad parapetem (parapet nad podlahou);
- *Překlad* (2 kliky): `Vp=2060`;
- *Strop* (2 kliky): `Vs=2650` (výška stropu);
- *Podlaha* (1 klik): `+0,150 (245,320)` – výška podlahy relativně k ±0,000 a v Bpv;
- *Trám* (od v1.57 3 kliky: 1. a 2. klik = jedna hrana průřezu – její délka je šířka, může být i šikmo; 3. klik = protější hrana – kolmá vzdálenost je výška; náhled = žlutý natočený obdélník se šířkou a výškou. Po 2 klicích Enter = postaru protilehlé rohy, osově): `250x(230)` = šířka x (výška) v mm zaokrouhlené na cm; umisťuje se vždy ručně – 1. klik začátek odkazové čáry u trámu, 2. klik lom, text nad vodorovnou čarou (hladina PREKLADY, plná čára);
- *Výška* (2 kliky): `2060`.
Tlačítko **Text 90°** (klávesa **B**, když je myš nad oknem pomocného řezu) zapnuté = text otočený o 90° (kolmo na čáru řezu, začíná u čáry a čte se zdola nahoru), vypnuté = text podél čáry.
Zaškrtnuté **ručně**: text se neumístí sám, ale visí na kurzoru (podél čáry řezu) a položíte ho klikem do půdorysu (Esc = zrušit) – když je na jednom místě víc údajů.

**Pravý klik** (bez tažení) zruší rozpracované měření – jen když není definovaná podlaha; při výběru podlahy zruší výběr. Pravé tažení dál posouvá pohled.

**Def. podlahy**: tlačítko *Def. podlahy* (nebo klávesa **V**, když je myš nad oknem pomocného řezu nebo je v něm fokus – zapíná i vypíná; i v zadokovaném okně) a klik na podlahu v řezu = podlaha se zapamatuje (zelená čára, na tlačítku její výška). Pak se podlaha už neklikne: Strop / Překlad / Výška = **1 klik**, Okno = 2 kliky (parapet, horní hrana). Platí i pro další pomocné řezy; znovu kliknout na tlačítko = zrušit.

**Špendlík v pomocném řezu**: prostřední klik do mračna v pomocném řezu = špendlík v půdorysu i v 3D náhledu (pohled pomocného řezu se nehýbe). A naopak: špendlík z výkresu nebo z 3D náhledu se ukáže i v pomocném řezu, pokud místo leží v řezu (z půdorysu jako jehla od podlahy ke stropu).
Každý druh má svou hladinu DGN (okno Uložit → Výšky z pomocného řezu; výchozí podle zakládacího seedu: okno a výška KOTY 16, překlad, strop a podlaha VYSKY 9; barva textu podle hladiny KOTY 135, VYSKY 162). Natočení textu se přenese i do DGN.

## Rozdělaná práce
Ikona složky uloží projekt CloudCompare (.bin) – mračno, kresbu, řezy, patra, body i nastavení
panelu a pohled. Pokračování: *File → Open* projekt, *Plugins → Řezy*, vybrat mračno – vše se obnoví.
(Uložit lze i přes *File → Save project*, jen se nezapamatuje poslední přiblížení pohledu; natočení půdorysu se do projektu zapíše hned při natočení / Sever nahoru.)

## Výstup V7
V okně Uložit zaškrtnete soubory: **každé patro zvlášť** (název_1NP.dgn, název_2NP.dgn …) a **řezy
s pohledy společně** (název_rezy.dgn – řezy v řadě, pohledy pod nimi, umístění jde upravit v tabulce).
Pokud je jen jeden půdorys bez řezů, uloží se jeden soubor pod zadaným názvem.
Velké souřadnice (S-JTSK) se do V7 vejdou díky automatickému posunu globálního počátku výkresu
(souřadnice v MicroStationu zůstanou skutečné).
Texty mají šířku písma polovinu výšky (např. 0,125 / 0,0625 m) a písmo č. 0 – styl (romans) se nastaví v MicroStationu.

Ikona diskety: **seed** (existující výkres – převezmou se jednotky a nastavení, nemění se),
**Globální počátek (GO)** – ze seedu, nebo tlačítkem *Z výkresu…* z vašeho cílového výkresu (výstup pak sedí i při připojení jako reference „coincident“; jiný GO v seedu = posun o rozdíl počátků), **Hladiny a barvy**, umístění řezů/pohledů ve výkresu (X/Y = levý konec, ±0,000),
výšky relativně nebo absolutně (Bpv), výška popisů. Řezy a pohledy jsou ve výkresu 2D
s popisem „Řez A-A'“ a „±0,000 = … m n. m. Bpv“ (hladina 14). Vložené texty mají vlastní
výšku a hladinu (výchozí 16 = KOTY) v okně Uložit.

**Rastr mračna (TIFF + .tfw)** – zaškrtnout v okně Uložit: ke každému půdorysu patra a ke každému řezu
a pohledu se uloží barevný obrázek mračna (LZW TIFF, výchozí 1 cm/pixel, velikost tečky 2 px) a world file .tfw.
Půdorys = body v tloušťce řezu patra v S-JTSK, řez = body v tloušťce řezu, pohled = body do hloubky pohledu
(bližší přes vzdálenější), vše přesně v místě řezu/pohledu ve výkresu. Názvy: *název_1NP.tif*,
*název_rezy_Rez_A-A.tif* … V MicroStationu: Raster Manager → Attach → poloha se načte ze souboru .tfw.

**Načíst V7** (karta Výstup) – výkres rozkreslený v MicroStationu (uložený jako V7) se načte do aktivního
půdorysu (S-JTSK) nebo řezu/pohledu a dá se dál doplňovat: úsečky, lomené čáry, tvary, oblouky, kružnice
(eliptické jako lomená čára) a texty; hladiny podle čísla, pro neznámé hladiny se nabídne založit nové
(stejné číslo, barva, tloušťka). Buňky, rastry a další prvky se vynechají (vypíše se počet). Celý import = jeden
krok Zpět. Při ukládání použijte nový soubor, nebo zaškrtněte *Uložit jen doplněné prvky*.

**Hladiny a barvy** (manažer hladin): název, barva na obrazovce, hladina/barva/tloušťka/styl pro plnou
i zakrytou čáru; *Přidat*, *Smazat* (čáry ze smazané hladiny se přesunou na zvolenou), *Nahoru/Dolů*.
Oblouky se ukládají jako oblouk (typ 16).

Nakreslené čáry jsou v seznamu objektů pod mračnem ve skupině *Výkres (Řezy)*
a uloží se s projektem CloudCompare (.bin).

## Měření plynulosti (F12)
Od v1.47 se celá vrstva popisků (texty, kóty, čísla / kódy / výšky změřených bodů) pamatuje jako obrázek okna a znovu se kreslí jen při posunu / přiblížení pohledu nebo změně kresby; při pohybu kříže se jen položí hotový obrázek. Každý text se navíc vyrobí jen jednou (paměť textur). V měření: „popisky (texty, kóty)“ = čas na snímek, „popisky – nové vykreslení“ = kolikrát se vrstva kreslila znovu. **Shift+F12** rychlé kreslení popisků vypne / zapne (kdyby s nějakou grafikou popisky zmizely nebo se kreslily špatně).
V okně kresby **F12** spustí měření (15 s, F12 = ukončit dřív): hýbejte myší tak, jak to seká. Pak se ukáže souhrn – počet pohybů myši a překreslení okna za sekundu a průměrný / nejdelší čas jednotlivých kroků (přichytávání, náhled, stavový řádek, vykreslení okna). Souhrn je i v konzoli CloudCompare a zkopírovaný ve schránce (Ctrl+V).

Od v1.50: seznam čar pro přichytávání se pamatuje mezi pohyby myši (přestaví se jen při změně výkresu nebo pohledu); 3D náhled a pomocný řez se po kreslení obnoví až po krátké pauze (0,3 s), ne po každé čáře.

## Rychlé kreslení čar (od v1.51)
Čáry výkresu kreslí vrstva Řezů (spolu s popisky, z obrázku okna), ne CloudCompare spolu s mračnem – po nakreslení nebo úpravě čáry se proto nepřekresluje mračno a klik je okamžitý i u velkého mračna. Data čar (ukládání, DGN, Zpět) se nemění; když se kreslení vypne, kreslí čáry zase CloudCompare. Přepínač **Řezy a pohledy → Zobrazení → Rychlé kreslení čar** nebo **Ctrl+F12** – vypnuto = čáry kreslí CloudCompare přesně jako dřív (pro porovnání). Okno **pomocného řezu** jde od v1.57.2 zadokovat jen vlevo nebo vpravo (nahoře se nevešlo a hlavní okno po něm nechávalo prázdné místo s čarou); zadokované nahoře / dole z dřívějška se při otevření vrátí na plovoucí. **Ctrl+Shift+F12** = diagnostika: výpis všech oken aplikace (třída, název, poloha, viditelnost, nativní podokna pomocného řezu a 3D náhledu) a ve Windows i nativní okno pod kurzorem myši (třída, program), okna nad kurzorem a všechna okna procesu – do konzole a do schránky, stačí vložit Ctrl+V do zprávy. Klávesa platí v celé aplikaci. Rozdíl: žlutý rámeček vybraného mračna (výběr v DB Tree) je jen kolem mračna, ne kolem mračna i čar.

### Čitelnost textů

Texty, které doplněk umisťuje (šířky a výšky dveří a oken, výšky z pomocného řezu, kóty), se natáčí čitelně **na obrazovce** podle natočení půdorysu: zleva doprava, svislý text zdola nahoru (čitelný zprava), nikdy vzhůru nohama; do ~2° od svislice se bere jako svislý, aby při malém natočení nepřeskakoval.

### Texty z pomocného řezu

Od v1.56 se texty z pomocného řezu (Překlad, Výška, Strop, Podlaha; Trám už dřív) **vždy umisťují ručně** – text visí na kurzoru, klik = položit (zaškrtávátko „ručně“ zrušeno). Okna, dveře a popis místnosti se zapisují automaticky jako dřív. K textu se uloží i změřená výška; když text upravíte (editace v pomocném řezu nebo později Upravit text), výška se přepočte podle čísla v textu (Vp=, Vs=, výška, okno `A(B)`, dveře, podlaha). Text, který nejde přečíst jako číslo, nechá uloženou výšku beze změny.
