# Port Directory Opus 5 na Linux

## Cel

Celem portu jest uruchomienie Directory Opus 5 na systemach Linux typu
Debian, początkowo przez doprowadzenie istniejącego kodu do kompilacji, a
następnie przez stopniowe dostarczanie runtime, renderowania i integracji z
systemem. Docelowo DOpus może działać jako zamiennik pulpitu, zachowujący
model okien, listerów, ikon i interakcji znany z AmigaOS.

Port powinien zachować istniejącą logikę aplikacji. Emulacji wymagają przede
wszystkim typy, ABI i usługi systemowe AmigaOS, podczas gdy mechanizmy Linux
powinny znajdować się za jednoznaczną granicą platformową.

## Podstawowa strategia portu

Prace należy prowadzić warstwowo:

1. Zdefiniować typy i ABI zgodne z kodem AmigaOS.
2. Doprowadzić kod do przejścia kompilacji składniowej.
3. Zaimplementować minimalny runtime: pamięć, listy, komunikaty, procesy i I/O.
4. Uruchomić program bez interfejsu graficznego lub z atrapą renderera.
5. Dodać obsługę ekranu, okien, wejścia i renderowania.
6. Dodać integrację z systemem plików, woluminami, drag-and-drop i aplikacjami
   Linux.
7. Przygotować tryb pulpitu oraz dedykowaną sesję Wayland.

Nie należy definiować `__AROS__` ani udawać innego systemu docelowego. Linux
powinien posiadać własny target i własny backend, na przykład
`DOPUS_TARGET_LINUX`.

### Proponowany podział warstwy zgodności

```text
compat/
├── types/          # BYTE, WORD, ULONG, IPTR, BPTR i zasady ABI
├── exec/           # listy, taski, porty, komunikaty, semafory
├── dos/            # Lock, Examine, FileInfoBlock, ścieżki i procesy
├── intuition/      # Screen, Window, IDCMP, gadgety i fokus
├── graphics/       # RastPort, bitmapy, pens, fonty i clipping
└── workbench/      # AppWindow, AppIcon, AppMessage i ikony

platform/linux/
├── filesystem/
├── process/
├── threading/
├── notifications/
└── desktop/

ui/
├── hosted/
├── wayland/
└── headless/
```

Typy o rozmiarze wynikającym z ABI AmigaOS powinny używać typów o stałej
szerokości, na przykład `ULONG` jako `uint32_t`. Typy przechowujące wskaźniki,
takie jak `IPTR`, powinny używać `uintptr_t`. Struktury zależne od dawnego
pakowania należy izolować, zamiast globalnie wymuszać `pack(2)` na całym
projekcie.

## DOpus jako zamiennik pulpitu

Określenie „zamiennik pulpitu” może oznaczać trzy różne tryby pracy. Powinny
one korzystać z tego samego API emulującego Intuition, lecz różnić się
backendem okien i renderowania.

| Tryb | Wierność DOpusowi | Integracja z aplikacjami Linux | Złożoność |
| --- | --- | --- | --- |
| Cały DOpus w jednym oknie lub fullscreen | bardzo wysoka | ograniczona | najniższa |
| Pulpit DOpusa pod istniejącym compositorem | średnia | dobra | średnia |
| Dedykowana sesja DOpus z compositorem | bardzo wysoka | pełna | wysoka |
| Własny compositor DOpusa | pełna kontrola | pełna | bardzo wysoka |

Najbezpieczniejszym pierwszym milestone jest uruchomienie całego ekranu
DOpusa wewnątrz jednej powierzchni Linux. Docelowym rozwiązaniem dla
rzeczywistego zamiennika pulpitu powinna być dedykowana sesja Wayland, w
której DOpus pełni rolę desktop shell, a compositor odpowiada za ekrany,
wejście i zewnętrzne aplikacje.

```text
DOpus Wayland session
├── Wayland compositor
│   ├── ekrany i urządzenia wejściowe
│   ├── fokus, kolejność okien i skróty globalne
│   ├── clipboard i zewnętrzny drag-and-drop
│   └── opcjonalnie XWayland
├── dopus-desktop
│   ├── backdrop
│   ├── ikony, dyski, left-outs i AppIcons
│   ├── zaznaczanie i rubber-band
│   └── dwuklik oraz menu pulpitu
├── dopus-core
│   ├── listery
│   ├── source/destination
│   ├── funkcje i filetypes
│   └── IPC
└── compatibility layer
    ├── Screen, Window i Layer
    ├── IDCMP i IntuiMessage
    ├── AppWindow i AppIcon
    └── graphics, DOS i Exec
```

Wayland pozwala compositorowi działać jako samodzielny display server albo
jako klient innego compositora. Dzięki temu ten sam projekt może najpierw
uruchamiać wirtualny ekran DOpusa w oknie, a później działać jako osobna
sesja. Zobacz [oficjalną dokumentację architektury Wayland](https://wayland.freedesktop.org/docs/html/).

## Okna i relacje między nimi

Najważniejsze relacje DOpusa są relacjami aplikacyjnymi, a nie właściwościami
systemowego window managera. Role source/destination są przechowywane jako
flagi listerów i zarządzane przez IPC w
[`source/Program/lister_activate.c`](../source/Program/lister_activate.c).
Dual lister również utrzymuje role paneli wewnątrz modelu DOpusa.

Pozwala to zachować bez zasadniczej zmiany:

- source/destination i blokowanie tych ról;
- dual lister;
- powiązania listerów z button bankami;
- requestery należące do listera;
- drag-and-drop między oknami DOpusa;
- aktywację, modalność i kolejność okien wewnętrznych.

W pierwszym backendzie wszystkie okna mogą być obiektami wewnętrznej sceny:

```text
CompatScreen
└── CompatWindow list
    ├── desktop/backdrop
    ├── lister A
    ├── lister B
    ├── button bank
    └── requester
```

W tym trybie DOpus sam kontroluje współrzędne, Z-order, fokus i hit-testing,
a Linux widzi jedno główne okno. Zapewnia to największą zgodność z Intuition
i jest dobrym środowiskiem do uruchamiania kolejnych fragmentów starego kodu.

W backendzie natywnym lister może zostać odwzorowany na `xdg_toplevel`, a
requester na okno potomne lub transient. `xdg_toplevel.set_parent` opisuje
relację rodzic–dziecko i pozwala compositorowi układać dialog nad jego
rodzicem. Standardowy `xdg-shell` nie udostępnia aplikacji dowolnego ustawiania
absolutnych współrzędnych okien głównych; ich położenie pozostaje częścią
polityki compositora. Zobacz
[specyfikację xdg-shell](https://gitlab.freedesktop.org/wayland/wayland-protocols/-/blob/main/stable/xdg-shell/xdg-shell.xml).

Jeżeli wymagane jest wierne odtwarzanie pozycji i kolejności okien również
względem zewnętrznych aplikacji, DOpus musi działać jako część dedykowanej
sesji i mieć kanał sterowania compositorem. Pisanie własnego compositora nie
powinno być pierwszym etapem. Najpierw należy użyć gotowego, małego compositora
i ograniczyć rolę DOpusa do desktop shell.

## Backdrop i dwuklik na pulpicie

Obecny kod wyraźnie rozdziela dwuklik na ikonie od dwukliku pustego tła.
Obsługa znajduje się w
[`source/Program/backdrop_buttons.c`](../source/Program/backdrop_buttons.c):

- dwuklik tej samej ikony wywołuje `backdrop_object_open()`;
- dwuklik pustego tła sprawdza odległość od pierwszego kliknięcia;
- dopuszczane jest przesunięcie około pięciu pikseli;
- poprawny dwuklik uruchamia `SCRIPT_DOUBLECLICK`;
- pojedyncze kliknięcie może rozpocząć rubber-band albo przeciąganie ikony.

Backend Linux powinien tłumaczyć zdarzenia wskaźnika na platformowo neutralny
odpowiednik `IntuiMessage`:

```c
IntuiMessage {
    .Class = IDCMP_MOUSEBUTTONS,
    .Code = SELECTDOWN,
    .MouseX = x,
    .MouseY = y,
    .Seconds = seconds,
    .Micros = micros,
    .Qualifier = qualifiers,
};
```

Znaczniki czasu powinny pochodzić z monotonicznego zegara. Warstwa zgodności
może zachować funkcję `DoubleClick()` albo zastąpić ją implementacją
korzystającą z ustawień systemowych, zachowując dotychczasowy kontrakt wobec
reszty kodu.

DOpus musi być właścicielem powierzchni tła. Zwykły klient Wayland nie może
odbierać kliknięć skierowanych do pulpitu należącego do innego shell, na
przykład GNOME. Pod obsługiwanym compositorem powierzchnię tła można utworzyć
przez `wlr-layer-shell`, który definiuje warstwy przeznaczone dla tapet,
paneli i innych części desktop shell. Jest to rozszerzenie zależne od
compositora, a nie część podstawowego protokołu Wayland. Zobacz
[wlr-layer-shell protocol](https://gitlab.freedesktop.org/wlroots/wlr-protocols/-/blob/master/unstable/wlr-layer-shell-unstable-v1.xml).

## Drag-and-drop oraz AppWindow

Obecna implementacja przeciągania rozpoznaje warstwę i okno pod kursorem,
sprawdza `AppWindow`, a następnie dostarcza odpowiedni komunikat. Na Linuxie
należy rozdzielić dwa przypadki:

- wewnątrz DOpusa: własny rejestr `CompatAppWindow` i obecna semantyka
  `AppMessage`;
- pomiędzy DOpusem i aplikacjami Linux: natywny Wayland drag-and-drop z
  formatami MIME, przede wszystkim `text/uri-list`.

W trybie pojedynczej powierzchni odpowiedniki `WhichLayer()` i
`WB_FindAppWindow()` powinny korzystać z wewnętrznego drzewa sceny. W trybie
natywnych okien przekroczenie granicy DOpusa powinno rozpocząć systemową
operację drag-and-drop.

Amigowy `AppIcon` nie ma bezpośredniego odpowiednika dostępnego wszystkim
programom Linux. DOpus może zachować AppIcons swoich procesów, a w dalszym
etapie udostępnić D-Bus API aplikacjom zainteresowanym taką integracją.

## Model zawartości pulpitu

Pulpit DOpusa nie powinien być na stałe utożsamiony z katalogiem
`~/Desktop`. Model powinien scalać kilka źródeł:

- przypięte pliki i katalogi jako odpowiednik left-outs;
- zamontowane woluminy udostępniane przez GIO lub UDisks2;
- AppIcons DOpusa;
- grupy;
- opcjonalną zawartość konfigurowalnego katalogu desktopowego.

Zapewni to zachowanie bliższe Workbenchowi niż typowy pulpit katalogowy.
Powiadomienia o zmianach plików mogą być realizowane przez GIO lub `inotify`,
ale powinny trafiać do istniejącego modelu notify DOpusa przez jeden adapter.

## Rekomendowany plan realizacji

### Etap 1: kompilowalny core

- dodać target Linux i podstawowe typy;
- usunąć zależność kompilacji od natywnych nagłówków AmigaOS;
- przygotować atrapy niedostępnych usług;
- uruchamiać syntax-only build dla kolejnych modułów;
- izolować założenia 32-bitowego ABI i pakowania struktur.

### Etap 2: headless runtime

- zaimplementować listy, pamięć, semafory, message ports i IPC;
- odwzorować DOS I/O, Lock i podstawowe operacje na plikach;
- umożliwić inicjalizację core bez renderera;
- dodać testy jednostkowe warstwy zgodności.

### Etap 3: hosted desktop

- zaimplementować `CompatScreen`, `CompatWindow` i listę warstw;
- utworzyć jedną natywną powierzchnię Linux;
- tłumaczyć wejście na IDCMP;
- odtworzyć backdrop, ikony, dwuklik i rubber-band;
- renderować wszystkie okna DOpusa w jednej scenie;
- uruchomić wewnętrzny drag-and-drop.

### Etap 4: integracja Linux

- mapować ścieżki, woluminy i uprawnienia;
- dodać powiadomienia o zmianach systemu plików;
- integrować clipboard i MIME drag-and-drop;
- uruchamiać programy Linux na podstawie filetypes;
- zastąpić lub zaadaptować ARexx i AppIcon przez IPC/D-Bus.

### Etap 5: natywne okna Wayland

- mapować listery na `xdg_toplevel`;
- mapować requestery na okna potomne/transient;
- zachować role source/destination wyłącznie w modelu DOpusa;
- traktować zapisane pozycje okien jako wskazówki, jeżeli DOpus nie kontroluje
  compositora;
- utrzymać hosted backend jako tryb zgodności i narzędzie testowe.

### Etap 6: dedykowana sesja DOpus

- uruchamiać DOpus jako desktop shell sesji Wayland;
- użyć gotowego compositora z odpowiednim API sterowania;
- dodać obsługę wielu monitorów, DPI, focus policy i globalnych skrótów;
- zapewnić clipboard, blokadę sesji, idle handling i awaryjne zamknięcie;
- opcjonalnie uruchamiać aplikacje X11 przez XWayland;
- rozważyć własny compositor dopiero wtedy, gdy gotowe rozwiązanie nie
  zapewni wymaganej semantyki okien.

Biblioteka [wlroots](https://wlroots.pages.freedesktop.org/wlroots/) może być
podstawą późniejszego compositora, ale przy pierwszych milestone zwiększałaby
zakres prac bez przybliżania uruchomienia istniejącej logiki DOpusa.

## Najważniejsza decyzja architektoniczna

API emulujące Intuition powinno posiadać wymienne backendy:

```text
Intuition compatibility API
├── headless backend
├── hosted scene backend
├── native Wayland client backend
└── Wayland session/compositor backend
```

Model `Screen`, `Window`, `Layer`, `AppWindow` i zdarzeń wejściowych musi
pozostać jednym źródłem prawdy. Poszczególne backendy mogą różnie prezentować
ten model, lecz nie powinny tworzyć osobnych implementacji relacji listerów,
selekcji ikon ani logiki pulpitu.

Takie podejście pozwala najpierw doprowadzić kod do kompilacji i uruchomienia,
następnie uzyskać wierny pulpit w jednej powierzchni, a dopiero później wejść
w obszar natywnych okien i pełnej sesji Linux.
