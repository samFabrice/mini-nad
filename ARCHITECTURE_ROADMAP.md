# mini-NAD — Architecture & Roadmap

> Document fil rouge du projet mini-NAD (BeagleBone Black, AM335x, ARMv7).
> Il décrit l'existant, la cible réaliste, et le chemin pour y arriver.
> Chaque milestone doit être **implémenté, compris, testé et debuggé** avant de passer au suivant.
>
> Dernière analyse du code : 2026-12-03 (commit `6b662df`). Révision 2 : repriorisation (D-Bus/modem et Buildroot avancés, tests court terme réduits).

## Légende des statuts

| Statut | Signification |
|---|---|
| **IMPLEMENTED** | Code présent, testé, fonctionnel. Défendable en entretien. |
| **EXPERIMENTED** | Prototype ou essai réalisé, observé, mais pas encore robuste ou testé. |
| **PLANNED** | Prévu dans la roadmap, pas encore commencé. |
| **STUDIED** | Étudié en théorie ou sur du code existant uniquement, sans implémentation propre. |

## Classes de priorité

| Classe | Signification |
|---|---|
| **MUST** | Fait partie du vrai daemon mini-NAD. |
| **SHOULD** | Laboratoire ou intégration secondaire, fortement souhaité. |
| **COULD** | Si le temps le permet. |
| **STUDY ONLY** | Compréhension conceptuelle, pas d'implémentation attendue. |

---

## Table des matières

1. [Synthèse du problème](#1-synthèse-du-problème) — dont [fil rouge visuel](#13-fil-rouge-visuel--où-en-est-on-)
2. [Objectifs et non-objectifs](#2-objectifs-et-non-objectifs)
3. [Architecture actuelle](#3-architecture-actuelle)
4. [Architecture cible](#4-architecture-cible)
5. [Diagramme global](#5-diagramme-global)
6. [Flux Netlink](#6-flux-netlink)
7. [Flux D-Bus / ModemManager](#7-flux-d-bus--modemmanager)
8. [Futur flux PRU](#8-futur-flux-pru)
9. [Responsabilités des composants](#9-responsabilités-des-composants)
10. [Dépendances entre composants](#10-dépendances-entre-composants)
11. [Décisions d'architecture](#11-décisions-darchitecture-adr)
12. [Alternatives étudiées](#12-alternatives-étudiées)
13. [Place de NetworkInterface](#13-place-de-networkinterface--décision)
14. [Event loop, epoll et threads](#14-progression-event-loop--epoll--threads)
15. [Stratégie de tests](#15-stratégie-de-tests)
16. [Roadmap 4 semaines](#16-roadmap-horizon-entretien--4-semaines)
17. [Roadmap 4 à 6 mois](#17-roadmap-horizon-projet-complet--4-à-6-mois)
18. [Risques techniques](#18-risques-techniques)
19. [Critères de fin par milestone](#19-critères-de-fin-par-milestone)
20. [Compétences développées](#20-compétences-développées)
21. [Formulations CV](#21-formulations-cv)
22. [Sujets d'entretien](#22-sujets-dentretien-associés)
23. [Revue de réalisme](#23-revue-de-réalisme)

---

## 1. Synthèse du problème

Un équipement embarqué connecté a souvent plusieurs **uplinks** : Ethernet, Wi-Fi, cellulaire LTE. Il faut :

1. **savoir à tout instant** quels uplinks existent, sont administrativement actifs, ont une porteuse, ont une adresse, ont une route, et fonctionnent réellement ;
2. **réagir aux changements** qui viennent de sources hétérogènes :
   - le **kernel** (liens, adresses, routes) via **rtnetlink** ;
   - des **daemons userspace** (ModemManager) via **D-Bus** ;
   - le **temps** (timeouts, hystérésis, sondes périodiques) ;
   - un **opérateur** via un client local (`mini-nadctl`) ;
3. **maintenir un modèle d'état cohérent**, puis éventuellement **décider** de l'uplink préféré : Ethernet, sinon Wi-Fi, sinon LTE, sinon Offline.

mini-NAD est un daemon C++17 qui répond à ce besoin à une échelle réaliste pour une personne. C'est une version d'apprentissage, inspirée du type de problème traité professionnellement sur CM26, **sans en reprendre le code**.

Le projet sert aussi de support à des **laboratoires séparés** : scheduling et temps réel, kernel et hardware, PRU. Ces laboratoires ne doivent pas polluer l'architecture réseau principale.

### 1.1 Fil rouge principal

Le projet est avant tout un approfondissement de **C++17 + Linux embarqué + networking Linux + programmation système + concurrence + IPC + debug sur cible**. Le but n'est **pas** d'accumuler des technologies : chaque brique répond à un besoin du daemon.

### 1.2 Chaîne conceptuelle du daemon

```text
kernel ──rtnetlink──▶ NetworkMonitor ──bytes──▶ NetlinkParser ──▶ NetworkEvent ─┐
                                                                                ▼
ModemManager ──D-Bus──▶ ModemMonitor ──▶ ModemEvent ──────────────────▶ EventProcessor
                                                                                │
                                                       NetworkState ◀───────────┤
                                                                                ▼
                                                  ConnectivityStateMachine ──▶ UplinkPolicy
```

Les laboratoires temps réel, kernel, MMIO, DMA et PRU sont **complémentaires** et restent hors de ce cœur.

### 1.3 Fil rouge visuel : où en est-on ?

```mermaid
flowchart TB
    subgraph NOW["✔ AUJOURD'HUI (M0)"]
        direction LR
        A1["FileDescriptor"] --> A2["NetworkMonitor<br/>prototype"] --> A3["RTM_NEWLINK<br/>std::cout"]
    end

    subgraph NEXT["▶ PROCHAIN (M1-M2) : priorité immédiate"]
        direction LR
        B1["NetworkMonitor<br/>I/O seule"] -- bytes --> B2["NetlinkParser"] --> B3["NetworkEvent"] --> B4["NetworkState<br/>dump initial"]
    end

    subgraph THEN["M3 : phase pédagogique, transitoire"]
        direction LR
        C1["NetworkMonitor<br/>std::thread"] -- push --> C2[("EventQueue")] -- pop --> C3["EventProcessor"]
    end

    subgraph FINAL["M4-M7 : architecture finale du daemon"]
        direction TB
        D1["Netlink"] --> EP["epoll"]
        D2["D-Bus sd-bus"] --> EP
        D3["timerfd"] --> EP
        D4["signalfd"] --> EP
        D5["ControlSocket (M9)"] --> EP
        EP --> D6["EventProcessor"] --> D7["NetworkState"] --> D8["ConnectivityStateMachine"] --> D9["UplinkPolicy"]
        D9 --> E1["Ethernet"]
        D9 --> E2["Wi-Fi"]
        D9 --> E3["LTE"]
    end

    subgraph LATER["M8+ : intégration puis extensions"]
        direction LR
        F1["Buildroot (M8, MUST)"] --> F2["rt / kernel / hardware labs"] --> F3["PRU"]
    end

    NOW ==> NEXT ==> THEN ==> FINAL ==> LATER

    classDef done fill:#dcfce7,stroke:#166534
    classDef next fill:#dbeafe,stroke:#1e40af,stroke-width:3px
    classDef later fill:#f3f4f6,stroke:#6b7280
    class NOW done
    class NEXT next
    class LATER later
```

---

## 2. Objectifs et non-objectifs

### Objectifs

| # | Objectif | Classe |
|---|---|---|
| O1 | Daemon C++17 propre, RAII systématique sur les ressources système | MUST |
| O2 | Observation continue des liens, adresses et routes via rtnetlink | MUST |
| O3 | Parsing Netlink **testable sans socket réel** | MUST |
| O4 | Modèle d'état interne cohérent (`NetworkState`), indexé par `ifindex` | MUST |
| O5 | Concurrence **justifiée** (producer-consumer, mutex, condition_variable) avec arrêt propre | MUST |
| O6 | Client D-Bus (sd-bus) vers ModemManager avec un **vrai modem LTE USB**, tôt dans la roadmap (M5-M6) | MUST |
| O7 | Machine à états de connectivité et politique d'uplink | MUST |
| O8 | Cross-compilation, debug distant gdbserver, tests host et cible | MUST |
| O9 | Intégration Buildroot dès que le cœur est stable (M8), sans attendre les labos | MUST |
| O10 | Event loop epoll / timerfd / signalfd / eventfd | SHOULD (devient nécessaire dès M4) |
| O11 | Contrôle local par Unix domain socket (`mini-nadctl`) | SHOULD |
| O12 | Laboratoire scheduling / jitter / priority inversion | SHOULD |
| O13 | Laboratoire kernel : char device, GPIO, MMIO, lecture d'un driver existant | SHOULD |
| O14 | PRU superviseur (heartbeat, timestamp) via RPMsg | SHOULD |
| O15 | Yocto, config et métriques persistantes, POSIX mqueue, fuzzing avancé, tests de charge | COULD |

### Non-objectifs

- **Pas** de remplacement de NetworkManager, systemd-networkd ou ConnMan en production.
- **Pas** de driver réseau ou modem complet : STUDY ONLY.
- **Pas** de DMA implémenté : étudié dans un driver existant (CPSW / CPDMA, EDMA). STUDY ONLY.
- **Pas** de FPGA ni de VxWorks : STUDY ONLY. Les concepts transférables sont nommés comme tels, sans prétendre à l'expérience.
- **Pas** de prétention « temps réel dur » : Linux, même PREEMPT_RT, est **mesuré** et non présenté comme un RTOS.
- **Pas** de framework générique (plugins, bus de messages interne, injection de dépendances automatique).
- **Pas** de configuration complexe : constantes puis arguments CLI. Un fichier INI reste COULD.
- **Pas** de technologie ajoutée uniquement pour le CV.

---

## 3. Architecture actuelle

### 3.1 Inventaire (analyse du dépôt)

| Fichier | Contenu | Statut |
|---|---|---|
| `src/FileDescriptor.{h,cpp}` | Wrapper RAII move-only : `valid/get/release/reset`, `noexcept` | IMPLEMENTED |
| `src/NetworkInterface.{h,cpp}` | Lecture sysfs `exists()` et `operState()`, racine sysfs injectable. Composant d'apprentissage, **avenir non décidé** (§13). | IMPLEMENTED |
| `src/NetworkMonitor.{h,cpp}` | Socket `NETLINK_ROUTE`, `RTMGRP_LINK`, `recv()` bloquant, décode **un** `RTM_NEWLINK` et l'affiche | EXPERIMENTED |
| `src/main.cpp` | Lit l'`operstate` de wlan0, attend **un** événement Netlink, puis termine | EXPERIMENTED |
| `tests/test_fileDescriptor.cpp` | 5 tests (défaut invalide, fermeture, move ctor, move assign, release) | IMPLEMENTED |
| `tests/test_networkInterface.cpp` | 5 tests avec fixture et faux sysfs dans un répertoire temporaire | IMPLEMENTED |
| `CMakeLists.txt`, `cmake/beaglebone-toolchain.cmake` | Lib statique et exécutable, warnings stricts, cibles ASan/UBSan/TSan, toolchain Bootlin armv7 glibc 2020.08 | IMPLEMENTED |

### 3.2 Vérifications effectuées lors de cette analyse (host WSL2)

| Vérification | Résultat |
|---|---|
| Build Debug host | OK |
| `ctest` : 10 tests | **10/10 OK** |
| `unit_tests_asan` (ASan + UBSan) | **OK** |
| `unit_tests_tsan` | **Échec à l'exécution** : `ThreadSanitizer: unexpected memory mapping`. C'est un problème connu d'ASLR entre noyau WSL2 et TSan, pas un bug du code. Contournement : `setarch $(uname -m) -R ./tests/unit_tests_tsan` ou `sudo sysctl vm.mmap_rnd_bits=28`. À régler **avant M3**. |
| Cross-build, déploiement SCP, gdbserver | Non vérifiés ici. Déclarés fonctionnels par l'auteur. |

### 3.3 Diagramme de l'existant

```mermaid
flowchart TB
    subgraph Kernel["Linux kernel"]
        SYSFS["/sys/class/net/*/operstate"]
        RTNL["rtnetlink RTMGRP_LINK"]
    end

    subgraph App["mini_nad_clion (process unique, 1 thread)"]
        MAIN["main.cpp"]
        NI["NetworkInterface<br/>sysfs reader"]
        NM["NetworkMonitor<br/>socket + recv + parse + print"]
        FD["FileDescriptor<br/>RAII"]
    end

    MAIN --> NI
    MAIN --> NM
    NM --> FD
    NI -- "ifstream" --> SYSFS
    NM -- "recv() bloquant, 1 fois" --> RTNL
    NM -- "std::cout" --> OUT["stdout"]
```

### 3.4 Constats techniques sur le code actuel

Ces constats sont des **points d'apprentissage**. Chacun est rattaché au milestone qui le traite. Aucun n'est corrigé dans le cadre de ce document.

| # | Constat | Fichier | Impact | Traité en |
|---|---|---|---|---|
| C1 | `waitForEvent()` ne traite que le **premier** message du buffer. Un datagramme Netlink peut en contenir plusieurs, il faut boucler avec `NLMSG_OK` / `NLMSG_NEXT`. | `NetworkMonitor.cpp:33` | Événements perdus | M1 |
| C2 | Pas de vérification `bytesRcv >= sizeof(nlmsghdr)` ni de `nlmsg_len`. | `NetworkMonitor.cpp:28-33` | Lecture hors buffer possible | M1 |
| C3 | Le nom est obtenu par `if_indextoname()` (ioctl supplémentaire), alors que `IFLA_IFNAME` est dans le message. C'est une course si l'interface disparaît, et c'est **impossible pour `RTM_DELLINK`**. | `NetworkMonitor.cpp:39` | Exception sur suppression d'interface | M1 |
| C4 | Les attributs `rtattr` ne sont pas parsés : `IFLA_IFNAME`, `IFLA_OPERSTATE`, `IFLA_CARRIER`. Seuls `IFF_UP` et `IFF_RUNNING` sont lus. | `NetworkMonitor.cpp` | État incomplet | M1 |
| C5 | `recv()`, parsing, transformation et affichage `std::cout` sont dans la même fonction, donc **non testable**. | `NetworkMonitor.cpp` | Pas de tests | **M1 : priorité immédiate** |
| C6 | Pas de `EINTR`, `ENOBUFS` (débordement du buffer socket) ni `MSG_TRUNC`. | `NetworkMonitor.cpp:28` | Robustesse | M2 (gestion simple ; stress test : COULD) |
| C7 | Pas d'état initial : seuls les changements sont vus, pas l'état au démarrage. Il manque le dump `RTM_GETLINK` + `NLM_F_DUMP`. | — | Modèle incohérent au boot | M2 |
| C8 | Sur wlan0, le kernel émet beaucoup de `RTM_NEWLINK` sans changement d'état utile (événements wireless). Il faut **dédupliquer** par diff d'état. | — | Bruit | M2 |
| C9 | `FileDescriptor::reset(fd)` avec `fd == fd_` ferme le FD **puis le conserve** : le FD est pendant. Cas rare mais testable. | `FileDescriptor.cpp:28` | Bug latent | M1 (petit fix + test) |
| C10 | `reset()` n'a pas de test dédié. | `test_fileDescriptor.cpp` | Couverture | M1 |
| C11 | `FileDescriptor.cpp/.h` apparaît **plusieurs fois** dans CMake : `LIB_SOURCES`, `LIB_HEADERS`, `add_library`, et aussi dans `add_executable`. L'objet est compilé deux fois et l'exécutable embarque sa propre copie. | `CMakeLists.txt:30-63` | Hygiène build, risque ODR | M1 |
| C12 | La fixture de test utilise un répertoire temporaire **fixe** (`mini_nad_test`) : collision possible avec `ctest -j`. | `test_networkInterface.cpp:10` | Tests flaky potentiels | M1 |
| C13 | Garde d'en-tête `NETWORMONITOR` (typo), `#include "net/if.h"` avec guillemets, message d'erreur sans espace dans `main`. | divers | Cosmétique | M1 |
| C14 | `main` lit `wlan0` en dur et s'arrête après un seul événement. | `main.cpp` | Pas encore un daemon | M2 |

---

## 4. Architecture cible

### 4.1 Principe directeur

> **Une boucle d'événements mono-thread possède l'état. Les threads n'existent que lorsqu'une activité est intrinsèquement bloquante ou doit être isolée.**

Conséquences :

- Toutes les sources qui **sont des FD** passent par **un seul epoll** dans le thread principal : socket Netlink, signalfd, timerfd, Unix socket de contrôle, FD du bus D-Bus (sd-bus), FD RPMsg de la PRU.
- L'état (`NetworkState`, machine à états) n'est **modifié que par ce thread**. Il n'a donc pas besoin de mutex.
- Les **threads secondaires** servent à :
  - `HealthMonitor` : sondes bloquantes (`getaddrinfo()` n'a pas de version non bloquante standard, plus des connexions TCP de test) ;
  - en phase d'apprentissage M3, l'acquisition Netlink avec un `recv()` bloquant. Ce thread est **volontairement transitoire** : il sert à comparer deux architectures, puis il est supprimé en M4 lors de la migration vers epoll (§14).
- Le pont entre threads secondaires et boucle principale est l'**`EventQueue`** : un producer-consumer thread-safe, réveillé dans epoll par un **eventfd**.

Ce modèle est celui de nombreux daemons système (systemd, NetworkManager via la main loop GLib, ModemManager). Il se défend bien en entretien : moins de verrous, donc moins de deadlocks et de races, et un ordre de traitement déterministe.

### 4.2 Couches

Utilitaires (`FileDescriptor`, `Logger`) → adaptateurs de sources (`NetworkMonitor` + `NetlinkParser`, `ModemMonitor` + `DBusConnection`, `HealthMonitor`, `PruLink`) → transport interne (`EventLoop`, `EventQueue`) → traitement (`EventProcessor`) → modèle (`NetworkState`) → décision (`ConnectivityStateMachine` + `UplinkPolicy`) → contrôle (`ControlServer`). Voir la chaîne §1.2, le diagramme §5 et les dépendances §10.

### 4.3 Composants retenus et composants écartés

Tous les composants listés au §9 sont retenus, chacun à partir du milestone indiqué. Ce tableau ne garde que les décisions non évidentes.

| Composant proposé | Décision | Raison |
|---|---|---|
| NetworkMonitor | **Retenu**, réduit à l'**I/O Netlink uniquement** | Plus aucun parsing ni `std::cout` |
| NetworkEvent | **Retenu** (types valeur) | Représentation C++ **indépendante des structures Linux** |
| NetworkState / InterfaceState | **Retenu** | **Seule source de vérité** de l'état courant, indexée par `ifindex` |
| NetworkInterface (sysfs) | **Transitoire**, issue non décidée | Ne doit pas devenir une 2ᵉ source de vérité (§13) |
| EventQueue | **Retenu** à partir de M3 | Pont inter-thread. Inutile sans thread secondaire. |
| RouteMonitor | **Écarté comme composant séparé** | Les routes arrivent par **le même socket Netlink** : extension du parser |
| Métriques temporelles | **Pas un composant** | Timestamps `CLOCK_MONOTONIC` dans les événements, compteurs dans `NetworkState` |
| Service D-Bus exposé par mini-NAD | **COULD** | Comparaison avec la Unix socket, pas indispensable |
| Thread pool, plugins, bus interne | **Écartés** | Aucun besoin réel |

---

## 5. Diagramme global

Architecture cible, fin du projet complet. Les éléments en pointillés appartiennent aux laboratoires ou aux extensions.

```mermaid
flowchart TB
    subgraph HW["Hardware BeagleBone Black"]
        ETH["CPSW eth0"]
        WIFI["Wi-Fi USB wlan0"]
        LTE["Modem LTE USB wwan0"]
        PRU["PRU0"] -. "timeout" .-> GPIO["GPIO / LED"]
    end
    subgraph K["Linux kernel"]
        RTNL["netdev + rtnetlink"]
        RPROC["remoteproc + rpmsg_pru"]
    end
    subgraph US["Userspace"]
        MM["ModemManager"] <--> DBUSD["dbus-daemon system bus"]
        CTL["mini-nadctl"]
        subgraph NAD["mini-NAD"]
            subgraph MAINT["Thread principal : EventLoop epoll"]
                NM["NetworkMonitor + NetlinkParser"]
                MMON["ModemMonitor + DBusConnection"]
                CS["ControlServer"]
                TS["timerfd / signalfd"]
                PL["PruLink"]
                EP["EventProcessor"] --> NS["NetworkState"]
                EP --> CSM["ConnectivityStateMachine + UplinkPolicy"]
                RM["RouteManager"]
            end
            HM["HealthMonitor (worker)"] -- "HealthEvent" --> Q["EventQueue + eventfd"]
        end
    end

    ETH & WIFI & LTE --- RTNL
    RTNL -- "RTM_NEWLINK / NEWADDR / NEWROUTE" --> NM -- "NetworkEvent" --> EP
    LTE -. "QMI / MBIM / AT" .- MM
    DBUSD <-- "signals, properties, methods" --> MMON -- "ModemEvent" --> EP
    CTL <-- "Unix socket" --> CS -- "ControlRequest" --> EP
    TS -- "TimerEvent / Shutdown" --> EP
    Q -- "eventfd readable" --> EP
    CSM -- "actions" --> RM -- "RTM_NEWROUTE" --> RTNL
    CSM -- "Simple.Connect" --> MMON
    PRU <-. "RPMsg" .-> RPROC <-. "fd" .-> PL -. "HardwareEvent" .-> EP

    classDef lab stroke-dasharray: 5 5
    class PRU,RPROC,PL,GPIO lab
```

---

## 6. Flux Netlink

### 6.1 Démarrage : abonnement puis dump initial

**Pourquoi c'est indispensable.** Les notifications Netlink ne décrivent que des **changements**. Si mini-NAD démarre alors que `wlan0` est déjà UP, le kernel n'enverra aucun message tant que rien ne change, peut-être pendant des heures. Sans dump initial, le daemon croirait le système Offline alors que Wi-Fi fonctionne, et la politique d'uplink prendrait de mauvaises décisions. Un redémarrage du daemon (crash, mise à jour, `systemctl restart`) doit aboutir au **même état** qu'un daemon qui tourne depuis le boot.

Séquence de démarrage :

1. **S'abonner** aux groupes Netlink (bind avec `nl_groups`).
2. **Demander un dump** des interfaces (`RTM_GETLINK` + `NLM_F_DUMP`).
3. **Construire `NetworkState`** à partir des réponses, jusqu'à `NLMSG_DONE`.
4. **Traiter les événements runtime**. Ceux arrivés pendant le dump sont appliqués dans l'ordre, et `apply()` est idempotent.

S'abonner **avant** de dumper ferme la fenêtre où un changement serait perdu. M2 traite les liens. Les dumps **adresses** (`RTM_GETADDR`) et **routes** (`RTM_GETROUTE`) suivent en M7, quand la politique d'uplink en a besoin.

```mermaid
sequenceDiagram
    autonumber
    participant K as Kernel rtnetlink
    participant NM as NetworkMonitor
    participant NP as NetlinkParser
    participant EP as EventProcessor
    participant NS as NetworkState

    NM->>K: socket(AF_NETLINK, SOCK_RAW, NETLINK_ROUTE)
    NM->>K: bind(nl_groups = LINK, puis + IPV4_IFADDR | IPV4_ROUTE en M7)
    NM->>K: send RTM_GETLINK, NLM_F_REQUEST | NLM_F_DUMP
    loop jusqu'à NLMSG_DONE
        K-->>NM: datagramme (N messages RTM_NEWLINK)
        NM->>NP: parse(bytes, len)
        NP-->>NM: vector of NetworkEvent
        NM->>EP: LinkEvent (source = Dump)
        EP->>NS: apply(event)
    end
    Note over NM,NS: M7 : idem RTM_GETADDR puis RTM_GETROUTE
    Note over NS: État initial cohérent, le daemon est "ready"
```

### 6.2 Régime établi : un câble Ethernet est débranché

```mermaid
sequenceDiagram
    autonumber
    participant HW as PHY / câble
    participant DRV as Driver cpsw
    participant K as rtnetlink
    participant EL as EventLoop epoll
    participant NM as NetworkMonitor
    participant NP as NetlinkParser
    participant EP as EventProcessor
    participant NS as NetworkState
    participant CSM as ConnectivityStateMachine

    HW->>DRV: perte de porteuse (IRQ PHY / polling MDIO)
    DRV->>K: netif_carrier_off(eth0)
    K-->>EL: socket Netlink lisible (EPOLLIN)
    EL->>NM: onReadable()
    NM->>NM: recv() non bloquant jusqu'à EAGAIN
    NM->>NP: parse(buffer)
    NP->>NP: boucle NLMSG_OK / NLMSG_NEXT<br/>parse rtattr IFLA_IFNAME, IFLA_OPERSTATE, IFLA_CARRIER
    NP-->>NM: LinkEvent{ifindex=2, name="eth0", oper=DOWN, carrier=0}
    NM->>EP: dispatch(Event)
    EP->>NS: apply(LinkEvent)
    NS-->>EP: changed = true (diff réel)
    EP->>CSM: onStateChanged(NetworkState)
    CSM->>CSM: UplinkPolicy : eth0 indisponible, candidat wlan0
    Note over CSM: M7 : démarre le timer d'hystérésis (timerfd)
```

### 6.3 Points clés du parser

| Sujet | Règle |
|---|---|
| Multi-messages | Un `recv()` peut contenir plusieurs `nlmsghdr` : boucler avec `NLMSG_OK` / `NLMSG_NEXT`. |
| Fin de dump | `NLMSG_DONE` termine un dump. `NLMSG_ERROR` doit être décodé (`nlmsgerr`). |
| Attributs | Parcours `IFLA_RTA` / `RTA_OK` / `RTA_NEXT`, en vérifiant la longueur à chaque pas. |
| Identité | **`ifindex` est la clé**, le nom est un attribut : il peut changer (renommage udev). |
| Suppression | `RTM_DELLINK` doit fonctionner sans appel système : le nom est lu dans `IFLA_IFNAME`. |
| C++17 | Pas de `std::span` (C++20) : interface `parse(const std::uint8_t* data, std::size_t len)` ou une petite vue maison. |
| Sécurité mémoire | Le parser ne fait **jamais** confiance aux longueurs annoncées. Vérifié par tests de cas limites sous ASan. Le fuzzing est COULD (§15). |
| Indépendance | Les types Linux (`nlmsghdr`, `ifinfomsg`, `rtattr`) ne sortent **jamais** du parser. `NetworkEvent` utilise des types C++ (`enum class OperState`, `std::string`, `bool`). |

---

## 7. Flux D-Bus / ModemManager

### 7.1 Pourquoi rtnetlink **et** D-Bus

| Question | rtnetlink | D-Bus |
|---|---|---|
| Qui détient l'information ? | **Le kernel** : netdevs, adresses, routes | **Un daemon userspace** : ModemManager |
| Nature | Socket datagramme kernel ↔ userspace, messages binaires TLV | Bus de messages userspace, objets, propriétés, signaux, typage |
| Ce qu'on y trouve | `wwan0` existe, est UP, a une adresse et une route | Le modem est enregistré sur le réseau, qualité signal, opérateur, état du bearer, SIM |
| Pourquoi pas l'autre ? | Le kernel ne connaît rien du protocole QMI / MBIM ni de l'état radio | ModemManager ne fait pas autorité sur la table de routage du kernel |

En une ligne : **rtnetlink = kernel networking** (interface `wwan0`, link state, adresse IP, route) ; **D-Bus = API du daemon ModemManager**, propriétaire de l'état fonctionnel du modem.

Les deux vues sont **complémentaires et doivent être réconciliées** :

> « Le modem est `Connected` selon ModemManager » **et** « `wwan0` est UP avec une adresse et une route selon le kernel » ⇒ l'uplink LTE est **disponible**.
> Le HealthMonitor dira ensuite s'il est **fonctionnel**.

### 7.2 Vocabulaire D-Bus appliqué à ModemManager

| Concept | Exemple ModemManager |
|---|---|
| Bus | **system bus** (`/run/dbus/system_bus_socket`) |
| Service name (well-known) | `org.freedesktop.ModemManager1` |
| Object path | `/org/freedesktop/ModemManager1/Modem/0`, `/org/freedesktop/ModemManager1/Bearer/0` |
| Interface | `org.freedesktop.ModemManager1.Modem`, `.Modem.Simple`, `.Bearer` |
| Propriétés | `Modem.State`, `Modem.SignalQuality`, `Modem.Bearers`, `Bearer.Connected`, `Bearer.Interface` |
| Signaux | `org.freedesktop.DBus.ObjectManager.InterfacesAdded/Removed`, `org.freedesktop.DBus.Properties.PropertiesChanged`, `Modem.StateChanged` |
| Méthodes | `ObjectManager.GetManagedObjects`, `Modem.Enable`, `Modem.Simple.Connect(a{sv})`, `Modem.Simple.Disconnect` |

À vérifier sur la cible avec `busctl tree org.freedesktop.ModemManager1` et `busctl introspect` **avant d'écrire du code**.

### 7.3 Séquence : apparition du modem puis connexion

```mermaid
sequenceDiagram
    autonumber
    participant M as Modem LTE USB
    participant K as Kernel qmi_wwan / cdc-wdm
    participant MM as ModemManager
    participant MMON as ModemMonitor (sd-bus, epoll)
    participant EP as EventProcessor
    participant NM as NetworkMonitor

    M->>K: énumération USB : /dev/cdc-wdm0 + wwan0
    K-->>NM: RTM_NEWLINK wwan0 (vue kernel)
    K-->>MM: udev : nouveau périphérique, probing QMI / MBIM / AT
    MMON->>MM: AddMatch signaux + GetManagedObjects() (au démarrage)
    MM-->>MMON: InterfacesAdded(/Modem/0)
    MMON->>EP: ModemEvent{Added, path=/Modem/0}
    MM-->>MMON: PropertiesChanged(Modem.State = Registered)
    MMON->>EP: ModemEvent{State = Registered}
    Note over EP: M7 : pas d'Ethernet ni de Wi-Fi utilisable,<br/>la politique choisit LTE
    EP->>MMON: action ConnectModem(apn)
    MMON->>MM: Modem.Simple.Connect({apn}) asynchrone
    MM->>M: démarre la session data
    MM-->>MMON: reply(bearer path)
    MMON->>EP: ModemEvent{BearerConnected, iface=wwan0, ip config}
    K-->>NM: RTM_NEWADDR + RTM_NEWROUTE wwan0 (après config IP)
    NM->>EP: AddressEvent / RouteEvent : uplink LTE disponible
```

> **Point d'attention.** ModemManager ne configure **pas** l'adresse IP de `wwan0` : c'est normalement le rôle de NetworkManager. mini-NAD devra soit appliquer la configuration du bearer (méthode `static` ou `dhcp`), soit s'appuyer sur un outil existant. C'est une décision à observer en M6 et à prendre en M7, et un excellent sujet d'entretien sur la séparation des responsabilités.

### 7.4 Choix de la bibliothèque D-Bus

| Option | Pour | Contre | Décision |
|---|---|---|---|
| **sd-bus** (libsystemd, API C) | API C claire, s'intègre à epoll (`sd_bus_get_fd`, `sd_bus_get_events`, `sd_bus_get_timeout`), pas de thread imposé, disponible dans Buildroot avec systemd | API C, donc wrappers RAII à écrire (c'est aussi un exercice utile) | **Recommandé** |
| sdbus-c++ | API C++ moderne, proxies générés | Sa boucle d'événements tend à imposer un thread dédié, et il masque une partie du protocole qu'on veut apprendre | Alternative, proche de l'environnement pro |
| GDBus (GLib) | Utilisé par ModemManager lui-même | Impose la main loop GLib, dépendance lourde | Écarté |
| libdbus (référence) | Bas niveau | Documentation elle-même déconseille son usage direct | Écarté |

### 7.5 `mini-nadctl` : Unix domain socket ou D-Bus ?

| Critère | Unix domain socket | D-Bus (mini-NAD expose un service) |
|---|---|---|
| Dépendances | Aucune (kernel) | dbus-daemon + fichier de policy `/etc/dbus-1/system.d/` |
| Disponible tôt dans le boot ou dans un rootfs minimal | Oui | Seulement après dbus |
| Intégration epoll | Native | Via sd-bus |
| Authentification | `SO_PEERCRED` (uid, gid, pid du client) | Policy XML + polkit éventuel |
| Protocole | À définir (texte ligne par ligne, ou TLV) | Typage, introspection, signaux fournis |
| Notifications push vers le client | À implémenter | Signaux natifs |
| Apprentissage | Sockets, framing, `SOCK_SEQPACKET`, permissions de fichier | **Côté serveur** D-Bus (complète le côté client vu avec ModemManager) |

**Décision recommandée : progression en deux temps.**

1. **M9 (SHOULD) : Unix domain socket** `SOCK_SEQPACKET` dans `/run/mini-nad/control.sock`, protocole texte minimal (`status`, `interfaces`, `uplink`, `metrics`). C'est simple, sans dépendance, et suffisant.
2. **COULD : exposer `org.mininad.Daemon1`** sur D-Bus (propriété `CurrentUplink`, signal `UplinkChanged`), **uniquement** pour comparer et savoir expliquer quand choisir l'un ou l'autre. Si c'est réalisé, les deux coexistent, sans remplacer la socket.

Argument d'entretien : *« Pour un outil de contrôle local, une Unix socket est suffisante et disponible plus tôt dans le boot. D-Bus devient pertinent quand plusieurs consommateurs doivent découvrir le service, recevoir des signaux, ou quand une policy d'accès centralisée est requise. »*

---

## 8. Futur flux PRU

**Rôle retenu : superviseur hardware déterministe et horodateur**, complémentaire de Linux. La PRU ne réimplémente rien de ce que Linux fait déjà.

Compétences visées : C bas niveau, firmware, communication inter-processeur (remoteproc / RPMsg), timing déterministe, registres et GPIO, interface software ↔ coprocesseur ↔ hardware. La PRU n'est **jamais** présentée comme un FPGA ou un RTOS.

### 8.1 Cas d'usage

| Cas | Description | Intérêt pédagogique |
|---|---|---|
| **Watchdog de vivacité** | mini-NAD envoie un heartbeat périodique (timerfd). Si la PRU ne le reçoit pas dans la fenêtre attendue, elle allume une LED (GPIO) et émet un événement. | Supervision indépendante de l'OS, timing déterministe |
| **Timestamp d'événement hardware** | Un front sur une entrée GPIO (bouton, signal externe) est horodaté par le timer IEP de la PRU (200 MHz) puis remonté. | Latence et déterminisme PRU comparés à une IRQ Linux |
| **Mesure du jitter Linux vu de l'extérieur** | La PRU mesure l'intervalle réel entre heartbeats. | Relie le labo temps réel à une mesure hardware |

### 8.2 Séquence

```mermaid
sequenceDiagram
    autonumber
    participant PL as PruLink (mini-NAD, timerfd)
    participant RP as /dev/rpmsg_pru30
    participant FW as Firmware PRU0 (C) + timer IEP
    participant G as GPIO / LED
    participant EP as EventProcessor

    Note over FW: Firmware chargé par remoteproc
    loop toutes les 100 ms
        PL->>RP: write HEARTBEAT{seq}
        RP->>FW: RPMsg (vring + interruption)
        FW->>FW: delta IEP = now - last, vérifie la fenêtre
    end
    alt heartbeat manquant > timeout
        FW->>G: LED ON
        FW->>RP: EVENT{HeartbeatTimeout, iep_ts, last_seq}
        RP-->>PL: fd lisible (epoll)
        PL->>EP: HardwareEvent{HeartbeatTimeout}
    else front GPIO en entrée
        FW->>RP: EVENT{Edge, iep_ts}
        RP-->>PL: fd lisible
        PL->>EP: HardwareEvent{Edge, ts}
    end
```

### 8.3 Ce qui est transférable, et ce qui ne l'est pas

| Transférable | Non revendiqué |
|---|---|
| Protocole de communication CPU ↔ coprocesseur (messages, numéros de séquence, timeouts) | Développement FPGA |
| Mémoire partagée, vrings, signalisation par interruption | VxWorks |
| Corrélation de deux bases de temps (IEP vs `CLOCK_MONOTONIC`) : estimation d'offset par aller-retour | Temps réel dur certifié |
| Découpage « logique déterministe sur coprocesseur, logique riche sur CPU applicatif » | |

---

## 9. Responsabilités des composants

| Composant | Responsabilité unique | Ne fait **pas** | Thread | Milestone | Classe |
|---|---|---|---|---|---|
| `FileDescriptor` | Ownership exclusif d'un FD, fermeture garantie | Lire ou écrire | — | M0 ✔ | MUST |
| `NetworkInterface` | Lecture sysfs (apprentissage). Avenir : suppression ou `InterfaceClassifier` statique. | Porter l'état dynamique | — | M0 ✔ | transitoire |
| `NetworkMonitor` | **I/O Netlink uniquement** : ouvrir, binder et abonner le socket, envoyer les requêtes dump, lire les datagrammes | Interpréter le contenu, afficher (`std::cout`) | M1-M2 : principal ; M3 : thread dédié ; M4+ : principal (epoll) | M0 proto → M1 | MUST |
| `NetlinkParser` | Buffer binaire → `std::vector<NetworkEvent>`. Fonction pure, sans I/O. | Accéder au socket, garder un état | — | M1 | MUST |
| `NetworkEvent` | Types valeur C++ indépendants de Linux : `LinkEvent` (M1), puis `AddressEvent`, `RouteEvent` (M7), avec timestamp monotone | Logique | — | M1 / M7 | MUST |
| `Event` | `std::variant` des familles d'événements (`NetworkEvent`, `ModemEvent`, `TimerEvent`, `ControlRequest`, `HealthEvent`, `HardwareEvent`, `Shutdown`) | — | — | M6 (quand une 2ᵉ famille apparaît) | MUST |
| `InterfaceState` | Valeur : ifindex, nom, kind (eth / wlan / wwan), flags, operstate, carrier, adresses, présence d'une route par défaut, horodatage du dernier changement | Lire sysfs ou Netlink | — | M2 | MUST |
| `NetworkState` | Table `ifindex → InterfaceState`, `apply(event) → bool changed`, compteurs | Décider | principal | M2 | MUST |
| `EventQueue<T>` | File thread-safe bornée : `push`, `pop` bloquant ou `try_pop`, `close()` pour l'arrêt. Notifie via condition_variable (M3) puis eventfd (M4+). | Traiter les événements | multi | M3 | MUST |
| `EventLoop` | Wrapper epoll : enregistrer un FD avec un callback, boucler, sortir proprement | Logique métier | principal | M4 | SHOULD→MUST |
| `EventProcessor` | Dispatcher (`std::visit`), appliquer à l'état, notifier la machine à états, logger | Faire de l'I/O | principal | M2 / M3 | MUST |
| `UplinkPolicy` | Fonction pure `NetworkState × ModemState → std::optional<Uplink>` selon Ethernet > Wi-Fi > LTE | Agir | — | M7 | MUST |
| `ConnectivityStateMachine` | États Offline / Selecting / Active(uplink) / Switching, hystérésis (timerfd), déclenchement des actions | Parser, faire de l'I/O directement | principal | M7 | MUST |
| `RouteManager` | Écrire les métriques de route par défaut via `RTM_NEWROUTE`, puis vérifier par l'écho Netlink | Décider | principal | M7 | MUST |
| `DBusConnection` | RAII `sd_bus*`, exposition du FD, des events et du timeout pour epoll, `process()` | Connaître ModemManager | principal | M5 | MUST |
| `ModemMonitor` | Abonnements ModemManager, traduction en `ModemEvent`, appels `Enable` / `Simple.Connect` / `Disconnect` | Décider quand se connecter | principal | M6 | MUST |
| `ControlServer` | Accepter les clients Unix socket, parser les requêtes, répondre depuis `NetworkState` | Modifier l'état sans passer par l'EventProcessor | principal | M9 | SHOULD |
| `mini-nadctl` | Binaire CLI client | — | — | M9 | SHOULD |
| `HealthMonitor` | Sondes périodiques par uplink (DNS, TCP connect avec `SO_BINDTODEVICE`), publication de `HealthEvent` | Modifier l'état directement | **worker** | M9 | SHOULD |
| `Logger` | Niveaux, format, sortie stderr (journald sous systemd) | Rotation, réseau | tous (thread-safe dès M3) | M1-M2 | MUST |
| `PruLink` | Ouvrir `/dev/rpmsg_pru30`, envoyer le heartbeat, décoder `HardwareEvent` | — | principal | M12 | SHOULD |
| `rt-lab` (binaire séparé) | Tâche périodique, mesure latence et jitter, priority inversion | Partager du code métier réseau | ses propres threads | M10 | SHOULD |
| `kernel-lab` (module C séparé) | Char device, `poll`, `ioctl`, wait queue, GPIO IRQ, MMIO | — | kernel | M11 | SHOULD |

---

## 10. Dépendances entre composants

Règle : **les dépendances descendent**. Le cœur (état, politique, machine à états) ne dépend d'aucune API système. Seuls les adaptateurs touchent Linux, D-Bus ou la PRU.

```mermaid
flowchart BT
    subgraph Util["Utilitaires"]
        FD["FileDescriptor"]
        LOG["Logger"]
    end
    subgraph Core["Cœur : testable sur host sans API système"]
        EV["Event : NetworkEvent / ModemEvent / ..."]
        NS["NetworkState / InterfaceState"]
        CSM["ConnectivityStateMachine + UplinkPolicy"]
        EP["EventProcessor"]
    end
    subgraph Adapt["Adaptateurs et infrastructure : API système"]
        NM["NetworkMonitor + NetlinkParser"]
        MM["ModemMonitor + DBusConnection"]
        RM["RouteManager"]
        OTH["EventLoop, EventQueue, ControlServer, HealthMonitor, PruLink"]
    end
    NS --> EV
    CSM --> NS
    EP --> NS
    EP --> CSM
    NM --> EV
    MM --> EV
    NM --> FD
    RM --> FD
    OTH --> FD
    EP --> LOG
```

`CSM` ne connaît pas directement `RouteManager` ni `ModemMonitor` : il émet des **actions** (par exemple `std::variant<SetPreferredRoute, ConnectModem, DisconnectModem>`) que l'`EventProcessor` exécute. La machine à états reste testable sans socket. Cette indirection se justifie dès M7. Avant M7, il n'y a pas d'actions.

---

## 11. Décisions d'architecture (ADR)

| ID | Décision | Justification | Milestone |
|---|---|---|---|
| ADR-01 | **Le parsing Netlink est séparé de l'I/O** | Tester avec des buffers construits ou capturés, raisonner sur la sécurité mémoire | M1 |
| ADR-02 | **`ifindex` est la clé d'identité**, pas le nom | Les noms changent (renommage udev), l'index est stable pendant la vie de l'interface | M1 / M2 |
| ADR-03 | **Dump initial après abonnement** | État cohérent au démarrage, sans fenêtre de perte | M2 |
| ADR-04 | **Déduplication par diff d'état** dans `NetworkState::apply` | wlan0 génère beaucoup de `RTM_NEWLINK` sans changement significatif | M2 |
| ADR-05 | **Producer-consumer avec un thread Netlink en M3, puis migration en epoll en M4** | Implémentation transitoire **volontaire** : apprendre réellement threads, mutex, condition_variable et shutdown, puis comparer avec l'event loop. Le thread Netlink est supprimé en M4. | M3 / M4 |
| ADR-06 | **Thread principal = propriétaire unique de l'état** | Pas de mutex sur l'état métier, ordre déterministe, moins de deadlocks | M4 |
| ADR-07 | **`EventQueue` conservée comme pont inter-thread** (+ eventfd) | Nécessaire pour les opérations réellement bloquantes (HealthMonitor) | M4 / M9 |
| ADR-08 | **sd-bus intégré dans epoll** plutôt qu'un thread D-Bus | Cohérent avec ADR-06, et on voit le protocole | M5 |
| ADR-09 | **Contrôle local par Unix socket `SOCK_SEQPACKET`** | Frontières de messages préservées, `SO_PEERCRED`, aucune dépendance | M9 |
| ADR-10 | **Mode observe avant mode act** | La politique tourne d'abord en « dry-run » (décision loggée), puis agit. Cela évite de casser l'accès SSH à la carte. | M7 |
| ADR-11 | **Politique = fonction pure, machine à états = mécanique** | Tester la politique par tables de vérité, la machine à états par séquences d'événements | M7 |
| ADR-12 | **Labos temps réel, kernel et PRU dans des cibles séparées** | Ne pas polluer le daemon. Seule l'intégration PRU (heartbeat) entre dans mini-NAD, et seulement à la fin. | M10 / M11 / M12 |
| ADR-13 | **Buildroot dès que le cœur est stable, avant les labos ; Yocto après (COULD)** | Build plus court, modèle mental plus simple (Kconfig, `make`), rootfs minimal compréhensible en entier. Fournit aussi la sysroot avec libsystemd. | M8 |
| ADR-14 | **`std::variant` pour `Event`** seulement à partir de la 2ᵉ famille d'événements | Ensemble fermé de types connus à la compilation, `std::visit` exhaustif. Avant M6, un seul type suffit. | M6 |
| ADR-15 | **Exceptions à la construction, codes d'erreur dans la boucle** | Un échec de setup est fatal et explicite. Une erreur transitoire (`EAGAIN`, `EINTR`, `ENOBUFS`) est gérée localement sans exception. | M2 |
| ADR-16 | **D-Bus et modem réel avant les fonctionnalités secondaires** | ModemManager est un cas d'usage professionnel central. Le contrôle local, la santé et les labos viennent après. | M5 / M6 |

---

## 12. Alternatives étudiées

| Sujet | Alternative | Pourquoi elle n'est pas retenue (ou pas encore) |
|---|---|---|
| Netlink | **libnl / libmnl** | Masquent ce qu'on veut apprendre. libmnl reste une option raisonnable à citer en entretien. |
| Netlink | Polling périodique de sysfs | Latence, coût CPU, pas d'événements, et on rate les changements brefs |
| Concurrence | Un thread par source | Plus de threads que de besoins, verrous sur l'état, ordre non déterministe |
| D-Bus | sdbus-c++, GDBus | Voir §7.4 |
| Contrôle | D-Bus, HTTP / REST, gRPC | HTTP et gRPC sont surdimensionnés pour un outil local. D-Bus est COULD (§7.5). |
| Politique | Laisser NetworkManager gérer | C'est la bonne réponse en production, mais on veut comprendre la mécanique. À dire explicitement en entretien. |
| Routage | Supprimer et ajouter des routes par défaut | Fenêtre sans route. **Jouer sur les métriques** est plus sûr. `ip rule` et les tables multiples sont à étudier pour le routage par source. |
| Modem | Commandes AT directes (termios) | ModemManager le fait déjà mieux. AT peut servir de labo de diagnostic, pas de chemin principal. |
| PRU | Mémoire partagée seule | Plus simple, mais sans notification : polling. RPMsg apporte le modèle message + interruption. À comparer. |
| Build | Yocto d'emblée | Courbe d'apprentissage et temps de build trop élevés pour 2 h/jour au départ |

---

## 13. Place de `NetworkInterface` : décision

### Constat

`NetworkInterface` lit `/sys/class/net/<if>/operstate` à la demande. Dans l'architecture cible, **l'état dynamique vient de Netlink** : dump initial et événements. Lire `operstate` dans sysfs ferait doublon et introduirait des courses (valeur lue à un instant différent de l'événement).

Il existe pourtant une information **que rtnetlink ne donne pas simplement** : le **type physique** de l'interface. Ethernet et Wi-Fi ont tous deux `ifi_type == ARPHRD_ETHER`. La distinction se lit dans sysfs :

- `/sys/class/net/<if>/wireless` ou `phy80211` présent ⇒ Wi-Fi ;
- `/sys/class/net/<if>/uevent` contient `DEVTYPE=wlan` ou `DEVTYPE=wwan` ;
- `/sys/class/net/<if>/device` absent ⇒ interface virtuelle.

(L'alternative est nl80211 via generic netlink : c'est surdimensionné pour ce besoin.)

### Ce que la classe a apporté

`NetworkInterface` a été utile pour apprendre `std::filesystem`, sysfs, l'injection de dépendance, les fixtures GoogleTest, le faux sysfs et les tests déterministes. Ces acquis restent valables quelle que soit son issue.

### Règle non négociable

`NetworkInterface` **ne doit pas devenir une seconde source de vérité** pour l'état réseau. L'état dynamique vient **exclusivement** de rtnetlink, et l'état courant est représenté par `NetworkState` → `InterfaceState`, indexés par `ifindex`.

### Issues possibles

| Option | Description | Verdict |
|---|---|---|
| Garder tel quel | Lecteur sysfs d'état | ✖ Doublon avec Netlink |
| En faire l'objet d'état | Ajouter flags, adresses, etc. | ✖ Mélange I/O et valeur, et l'état serait mis à jour par deux sources |
| **A. Supprimer** | Supprimée dès qu'elle devient redondante, typiquement quand `main` n'appelle plus `operState()` (M2) | ✔ Possible |
| **B. `InterfaceClassifier`** | Réduite à des informations **statiques**, difficiles ou inutiles à obtenir par rtnetlink (kind eth / wlan / wwan), lues **une fois** à la découverte d'un ifindex. Conserve la DI `sysfsRoot` et la fixture. | ✔ Possible |

### Décision

- **M2** : `InterfaceState` (struct valeur) devient la représentation de l'état. `main` cesse d'utiliser `operState()`.
- **Pas de décision aujourd'hui** entre A et B. Elle sera prise en **M7**, quand la politique d'uplink aura réellement besoin de distinguer Ethernet, Wi-Fi et LTE. Si un critère plus simple suffit (nom, `ifi_type`, ou interface désignée par ModemManager via `Bearer.Interface`), l'option A s'impose.
- `NetworkInterface` n'est donc **pas** un composant obligatoire de l'architecture finale.

---

## 14. Progression event loop / epoll / threads

### 14.1 Trois concepts distincts

| Concept | Répond à la question | Exemple dans mini-NAD |
|---|---|---|
| **epoll** | *Comment attendre plusieurs sources d'I/O avec un seul thread ?* | Netlink + signalfd + timerfd + Unix socket + sd-bus dans une seule boucle |
| **Threads** | *Comment exécuter des activités **réellement** concurrentes, ou isoler un appel bloquant ?* | HealthMonitor : `getaddrinfo()` bloquant, sondes avec timeout |
| **Producer-consumer** | *Comment découpler l'acquisition du traitement, avec un débit et un cycle de vie différents ?* | `EventQueue` entre le worker HealthMonitor (producteur) et la boucle principale (consommateur) |

En résumé : **epoll = attendre plusieurs I/O efficacement** ; **`std::thread` = exécuter des activités concurrentes** ; **producer-consumer = découpler production et traitement**. Ces trois notions **ne sont pas équivalentes** et ne se remplacent pas l'une l'autre. Elles se **combinent** : un producteur sur un thread pousse dans une queue, et la queue réveille la boucle epoll du consommateur via un **eventfd**.

> Sur la BBB **monocœur**, les threads n'apportent **aucun parallélisme CPU**. Ils apportent de la **concurrence** : un thread bloqué n'empêche pas les autres d'avancer. C'est une distinction précise, très appréciée en entretien.

### 14.2 Introduction de chaque mécanisme

| Phase | Mécanisme | Introduit en | Besoin réel qui le déclenche |
|---|---|---|---|
| A | `recv()` bloquant dans `main` | M0 ✔ | Premier contact avec Netlink |
| A | Boucle `while` + `recv()` | M2 | Monitoring continu |
| B | `std::thread` NetworkMonitor + `EventQueue` (mutex + condition_variable) + EventProcessor consommateur | M3 | Découpler l'acquisition bloquante du traitement, apprendre producer-consumer, ownership du thread, `join` |
| B | `std::atomic<bool>` stop flag | M3 | Arrêt coopératif. On découvre qu'il **ne suffit pas** à débloquer un `recv()`. |
| B | `shutdown()` / timeout du socket pour débloquer | M3 | Problème concret de clean shutdown d'un thread bloqué |
| C | **signalfd** | M4 | SIGINT / SIGTERM traités dans la boucle, sans handler async-signal-unsafe |
| C | **epoll** | M4 | Il y a désormais **≥ 2 FD** pertinents à attendre (Netlink + signalfd). Le thread Netlink est supprimé. |
| C | Socket Netlink `SOCK_NONBLOCK` | M4 | Lecture jusqu'à `EAGAIN` dans un callback epoll |
| C | **eventfd** | M4 | Réveiller epoll quand l'`EventQueue` reçoit un élément d'un autre thread |
| C | FD sd-bus dans epoll | M5 | D-Bus, puis ModemManager (M6) |
| C | **timerfd** | M7 | Hystérésis, timeouts |
| C | Unix socket dans epoll | M9 | `ControlServer` |
| C | Worker thread durable | M9 | Sondes bloquantes HealthMonitor |
| C | FD RPMsg dans epoll | M12 | PRU |

> Entre M4 et M9, l'`EventQueue` n'a plus de producteur en production. Elle reste en place, testée, pour le HealthMonitor. Si M9 est sacrifié, la retirer plutôt que la garder sans usage.

**Raisonnement à tenir en entretien :** *« J'ai d'abord utilisé un worker bloquant + producer-consumer pour travailler la concurrence. Quand plusieurs FD sont apparus, j'ai migré les sources d'I/O vers epoll et conservé les threads uniquement pour les opérations réellement bloquantes. »*

### 14.3 Évolution du modèle d'exécution

```mermaid
flowchart LR
    subgraph S0["Phase A, M0-M2 : séquentiel"]
        A0["main"] --> B0["while recv bloquant"] --> C0["parse + print"]
    end

    subgraph S3["Phase B, M3 : producer-consumer (transitoire)"]
        A3["Thread Netlink<br/>recv bloquant"] -- push --> Q3[("EventQueue<br/>mutex + cv")]
        Q3 -- "pop bloquant" --> B3["Thread principal<br/>EventProcessor"]
        S3SIG["SIGINT"] -. "stop + close queue<br/>+ débloquer recv" .-> A3
    end

    subgraph S4["Phase C, M4+ : event loop + workers"]
        EL4["EventLoop epoll<br/>thread principal"]
        NL4["Netlink fd"] --> EL4
        SF4["signalfd"] --> EL4
        TF4["timerfd"] --> EL4
        EF4["eventfd"] --> EL4
        W4["Worker HealthMonitor"] -- push --> Q4[("EventQueue")]
        Q4 -- notify --> EF4
    end

    S0 ==> S3 ==> S4
```

### 14.4 Clean shutdown (cible)

1. SIGTERM arrive sur **signalfd** et devient un `ShutdownEvent` dans la boucle.
2. La boucle arrête d'accepter de nouveaux événements et demande l'arrêt des workers (`stop` atomique + `EventQueue::close()` + réveil des workers bloqués).
3. `join()` de chaque worker. Le destructeur de l'objet qui possède le thread doit joindre : RAII. Pas de `detach()`.
4. Les objets sont détruits dans l'ordre inverse de leur construction, et les FD se ferment via `FileDescriptor`.
5. Code de sortie 0. systemd voit un arrêt propre.

Tests associés : envoyer SIGTERM pendant un `recv()`, pendant une sonde HealthMonitor, et avec une queue pleine. Vérifier avec TSan et Valgrind (ou ASan) : aucune fuite de FD, aucun thread non joint.

### 14.5 Synchronisation : là où elle est justifiée

| Primitive | Utilisation réelle | Où |
|---|---|---|
| `std::mutex` + `std::condition_variable` | `EventQueue` (M3), attente avec prédicat, gestion des réveils parasites | `EventQueue` |
| `std::atomic<bool>` | Drapeau d'arrêt des workers | HealthMonitor |
| eventfd | Notification inter-thread vers epoll | `EventQueue` (M4+) |
| `std::scoped_lock` sur plusieurs mutex | **Labo uniquement** : démonstration de deadlock par ordre de verrouillage, puis correction | tests / rt-lab |
| `pthread_mutexattr_setprotocol(PTHREAD_PRIO_INHERIT)` | **Labo RT** : `std::mutex` n'expose pas le protocole, il faut un wrapper RAII pthread | rt-lab |
| Sémaphore POSIX (`sem_t`) | **Labo / étude** : comparaison avec condition_variable. `std::counting_semaphore` est C++20, hors scope. | rt-lab (COULD) |

---

## 15. Stratégie de tests

### 15.1 Fondamentaux avant entretien (horizon 4 semaines)

| Élément | Exemple | Milestone |
|---|---|---|
| GoogleTest + ASan / UBSan | Déjà en place, à garder vert | M0 ✔ |
| Tests `FileDescriptor` et `NetworkInterface` existants | + test de `reset()` sur le même FD | M0 ✔ / M1 |
| `NetlinkParser` sur **buffers construits** | Multi-messages, `RTM_DELLINK`, `NLMSG_ERROR`, attribut tronqué | M1 |
| **Au moins un buffer capturé sur BBB** | Hexdump d'un vrai `RTM_NEWLINK` wlan0, utilisé en fixture | M1 |
| `NetworkState` | Dump puis événements, déduplication du bruit wlan0 | M2 |
| Intégration network namespace, **si réalisable** | `unshare -rn` puis `ip link add dummy0 type dummy` : vrais événements Netlink sans root ni impact sur le réseau du PC | M2 |
| Producer-consumer | `EventQueue` : plusieurs producteurs, `close()`, arrêt ; **TSan si WSL le permet** (R5) | M3 |
| GDB / gdbserver sur cible | `info threads`, `thread apply all bt`, un deadlock provoqué puis corrigé | M3 |

Règle de scope : **ne pas passer plusieurs semaines à industrialiser les tests du parser.** Quelques cas limites bien choisis valent mieux qu'une infrastructure.

### 15.2 Plus tard (avec le milestone concerné) ou COULD

| Élément | Quand |
|---|---|
| Tables de vérité `UplinkPolicy`, séquences avec horloge injectée pour la machine à états | M7 |
| Faux ModemManager minimal (dbusmock simple ou petit service mock) | M6, version simple uniquement |
| `strace` sur cible pour vérifier `epoll_wait` / `recvmsg` | M4, ponctuel |
| Fuzzing du parser (libFuzzer / AFL++) | COULD |
| Stress `ENOBUFS` élaboré, centaines de toggles, tests de charge | COULD |
| Infrastructure dbusmock complexe | COULD |

### 15.3 Matrice exigences → preuve

| Exigence | Preuve |
|---|---|
| Aucun FD fuité | Tests `FileDescriptor` + `ls /proc/<pid>/fd` avant et après un scénario |
| Parser robuste | Cas limites sous ASan (fuzzing : COULD) |
| État initial cohérent | `dummy0` (ou wlan0 sur cible) déjà UP **avant** le démarrage, présent dans l'état |
| Pas de race | Tests `EventQueue` (TSan si disponible) |
| Clean shutdown | SIGTERM pendant `recv()` : exit code 0, aucun thread restant |
| Politique correcte, pas de flapping | Tables de vérité + séquences d'événements (M7) |
| Intégration ModemManager | Scénario cible avec modem réel (M6) |
| Bascule réelle | Débrancher eth0 sur cible et mesurer le temps de bascule (M7) |
| Jitter mesuré | Histogrammes rt-lab (M10) |

### 15.4 Journal technique

Tenir un fichier `docs/JOURNAL.md` (à créer **par l'auteur** au moment voulu), avec une entrée par problème rencontré : symptôme → hypothèses → outil utilisé (GDB, strace, TSan…) → cause → correction → test ajouté. C'est la meilleure matière première pour les entretiens.

---

## 16. Roadmap horizon entretien : 4 semaines

Budget : **~2 h/jour, soit environ 10 à 14 h par semaine**. Chaque semaine comporte une marge d'environ 20 %.

```mermaid
gantt
    title Horizon entretien (4 semaines, ~2 h/jour)
    dateFormat YYYY-MM-DD
    axisFormat %d/%m
    section S1 - M1
    Hygiène CMake + fix reset + test FD         :m1a, 2026-12-07, 1d
    NetworkEvent + NetlinkParser + tests host   :m1b, after m1a, 4d
    NetworkMonitor simplifié, sans std::cout     :m1c, after m1b, 2d
    section S2 - M2
    Monitoring continu + EINTR / ENOBUFS simple :m2a, after m1c, 2d
    Dump initial + NetworkState par ifindex     :m2b, after m2a, 3d
    Déduplication + test netns si réalisable    :m2c, after m2b, 2d
    section S3 - M3
    EventQueue mutex + cv + tests               :m3a, after m2c, 3d
    Thread NetworkMonitor + clean shutdown      :m3b, after m3a, 2d
    GDB cible threads + deadlock contrôlé       :m3c, after m3b, 2d
    section S4 - M4
    signalfd + epoll + eventfd, fin du thread   :m4a, after m3c, 4d
    Comparaison thread vs event loop            :m4b, after m4a, 1d
    D-Bus busctl (+ appel sd-bus si réaliste)   :m4c, after m4b, 2d
```

### Semaine 1 : M1, NetworkEvent + NetlinkParser + NetworkMonitor simplifié (priorité immédiate)

- Hygiène rapide (une séance au plus) : CMake (C11), `reset()` sur le même FD (C9, C10), répertoire de fixture unique (C12).
- `NetworkEvent` : `LinkEvent` (ifindex, nom, flags, operstate, carrier, nouveau ou supprimé, timestamp) en types C++ indépendants de Linux.
- `NetlinkParser` : boucle `NLMSG_OK` / `NLMSG_NEXT`, parsing `rtattr`, `RTM_DELLINK`, `NLMSG_ERROR`, validation des longueurs.
- `NetworkMonitor` = I/O uniquement. Les `std::cout` disparaissent, l'affichage passe dans `main` ou un logger minimal.
- Tests host sur buffers construits + **un buffer capturé sur la BBB**.

### Semaine 2 : M2, monitoring continu + dump initial + NetworkState

- Boucle continue, `EINTR`, `ENOBUFS` géré simplement (re-dump), `MSG_TRUNC`.
- Abonnement **puis** dump `RTM_GETLINK` (§6.1). Test clé : wlan0 déjà UP avant le démarrage.
- `InterfaceState` + `NetworkState` indexé par **ifindex**, `apply()` avec diff pour dédupliquer.
- `main` n'utilise plus `NetworkInterface::operState()`.
- Test `unshare -rn` + `dummy0` **si réalisable** en moins d'une séance. Sinon, test manuel sur cible.

### Semaine 3 : M3, threads et producer-consumer (phase pédagogique)

- `EventQueue<T>` bornée : mutex, condition_variable avec prédicat, `close()`, politique quand la queue est pleine (choisie et justifiée).
- `NetworkMonitor` dans un `std::thread` producteur. `EventProcessor` consomme dans le thread principal. Ownership clair du thread : la classe qui le crée le joint.
- Clean shutdown : constater que le flag atomique ne débloque pas `recv()`, puis résoudre (shutdown du socket ou `SO_RCVTIMEO`) et documenter le choix.
- Une race et un deadlock provoqués dans des tests isolés, observés (TSan si disponible, GDB sur cible), puis corrigés.

### Semaine 4 : M4, event loop + premiers pas D-Bus

- `signalfd` + `epoll` + `eventfd` : Netlink et signaux dans une seule boucle. **Le thread Netlink est supprimé** (ADR-05).
- Comparaison écrite thread vs event loop : complexité, shutdown, déterminisme.
- D-Bus **concret** sur la BBB : `busctl list`, `tree`, `introspect`, `monitor`, `get-property` sur `org.freedesktop.hostname1` ou `systemd1`.
- **Si réaliste** (sysroot, R3) : premier appel sd-bus en lecture seule (`ListNames` ou propriété `Hostname`). Sinon, c'est le premier livrable de M5.
- **Commander le modem LTE** (et le hub USB alimenté) cette semaine, pour qu'il soit disponible en M6.

### Résultat attendu à 4 semaines

Un daemon qui démarre, construit son état initial par Netlink, suit en continu les liens de la BBB et s'arrête proprement sur SIGTERM. Il a été debuggé à distance avec GDB, avec des threads.

Défendable **réellement** en entretien : C++17 / RAII, cross-compilation ARM, GDB distant, file descriptors, rtnetlink, architecture testable, parsing binaire, producer-consumer, `std::thread`, mutex, condition_variable, clean shutdown, epoll, signalfd, et des bases D-Bus **observées concrètement** (pas encore de client complet).

---

## 17. Roadmap horizon projet complet : 4 à 6 mois

Estimations en semaines à ~12 h/semaine, **après** les 4 premières semaines.

| Milestone | Contenu | Durée estimée | Classe | Dépend de |
|---|---|---|---|---|
| **M5** D-Bus : exploration et premier client sd-bus | Sysroot avec libsystemd (R3), `DBusConnection` RAII intégré dans epoll, lecture de propriétés, réception d'un signal (`PropertiesChanged` d'un service systemd), appel asynchrone. Mise en service du modem avec `mmcli` uniquement. | 1,5 sem | MUST | M4 |
| **M6** Modem LTE réel + ModemManager (observe) | Hub USB alimenté, SIM, APN ; `ModemMonitor` (GetManagedObjects, InterfacesAdded/Removed, PropertiesChanged) ; `ModemEvent` ; `Event` devient un `std::variant` ; corrélation avec `wwan0` côté Netlink ; faux ModemManager simple | 3 sem | MUST | M5, matériel |
| **M7** Machine à états + politique d'uplink | Dumps et événements adresses / routes (même socket), `UplinkPolicy` pure, `ConnectivityStateMachine` + hystérésis timerfd, décision A/B sur `NetworkInterface` (§13), **mode observe** puis **mode act** : `RouteManager` (métriques), `Simple.Connect` / `Disconnect`, config IP du bearer ; mesure du temps de bascule ; unit systemd sur Debian | 3,5 sem | MUST | M4, M6 |
| **M8** Buildroot | `beaglebone_defconfig`, init systemd, dbus, ModemManager, package `mini-nad` (CMake), overlay rootfs, unit, **SDK Buildroot comme nouvelle sysroot**, boot sur SD. Chaîne à savoir expliquer : Boot ROM → SPL → U-Boot → kernel + Device Tree → rootfs → systemd → D-Bus → ModemManager → mini-NAD. | 3 sem | MUST | M7 |
| **M9** Contrôle local + HealthMonitor | `ControlServer` Unix socket `SOCK_SEQPACKET`, `SO_PEERCRED`, `mini-nadctl` (`status`, `interfaces`, `metrics`) ; worker HealthMonitor (DNS / TCP par interface) via `EventQueue` + eventfd | 2,5 sem | SHOULD | M7 |
| **M10** Labo temps réel (`rt-lab`, binaire séparé) | Voir §17.1 | 2 sem | SHOULD | M0 (indépendant) |
| **M11** Labo kernel / hardware | Module out-of-tree : char device, `open` / `read` / `write` / `ioctl` / `poll`, wait queue ; GPIO (libgpiod côté user, IRQ + threaded IRQ côté kernel) ; MMIO avec `readl` / `writel`, `ioremap`, rôle de `volatile` côté hardware ; **lecture du driver CPSW** (NAPI, CPDMA, `netif_carrier_*`), qui relie le labo au flux Netlink ; DMA : STUDY ONLY | 2 sem | SHOULD | M8 |
| **M12** PRU superviseur | Toolchain PRU, firmware C minimal (LED), remoteproc, RPMsg echo, puis heartbeat + timeout + GPIO, timestamp IEP, `PruLink` dans epoll, `HardwareEvent`, mesure externe du jitter Linux | 2,5 sem | SHOULD | M4, M8 |
| **M13** Extensions | Yocto (layer + recipe + service), service D-Bus exposé par mini-NAD, config INI, métriques persistantes, POSIX mqueue / shm, fuzzing | selon le temps | COULD | M8 |

**Totaux :**

- **Cœur du daemon jusqu'à Buildroot (M1-M8) : environ 15 semaines, soit environ 4 mois.** C'est la partie prioritaire.
- **M9 à M12 : environ 9 semaines de plus.** Total d'environ 6 mois.
- **M13 (Yocto, etc.) hors des 6 mois.**

Ordre flexible : **M10** est indépendant et peut être intercalé pendant l'attente du modem. epoll / signalfd (M4), SHOULD dans la nomenclature, sont dans le chemin critique car indispensables dès plusieurs FD. Si le temps manque, appliquer l'ordre de sacrifice du §23, **jamais** aux dépens de M1 à M8.

### 17.1 Laboratoire temps réel (M10)

Objectif : produire **des mesures réelles et des conclusions chiffrées**, pas une démonstration.

- Tâche périodique sur `CLOCK_MONOTONIC` : `clock_nanosleep(TIMER_ABSTIME)` vs `sleep_until` vs timerfd.
- Wake-up latency, jitter, deadline misses (histogrammes).
- `SCHED_OTHER` / `SCHED_FIFO` / `SCHED_RR`, priorités, `mlockall`, avec et sans charge CPU (`stress-ng`), comparaison avec `cyclictest`. Comparaison avec PREEMPT_RT si un noyau RT est disponible.
- Priority inversion reproduite, puis corrigée par `PTHREAD_PRIO_INHERIT` (wrapper RAII pthread, car `std::mutex` n'expose pas le protocole).
- **CPU affinity : étudiée, ou testée sur PC multicœur uniquement.** La BBB est monocœur, l'affinity n'y est pas mise en avant.
- Linux généraliste n'est **jamais** présenté comme un RTOS.

```mermaid
flowchart LR
    M0["M0 ✔<br/>Socle"] --> M1["M1<br/>Parser"] --> M2["M2<br/>État"] --> M3["M3<br/>Prod-cons"] --> M4["M4<br/>epoll"]
    M4 --> M5["M5<br/>D-Bus sd-bus"] --> M6["M6<br/>Modem / MM"] --> M7["M7<br/>SM + Policy"] --> M8["M8<br/>Buildroot"]
    M7 --> M9["M9<br/>ctl + Health"]
    M8 --> M11["M11<br/>Kernel lab"]
    M8 --> M12["M12<br/>PRU"]
    M0 --> M10["M10<br/>rt-lab"]
    M8 --> M13["M13<br/>COULD : Yocto…"]

    classDef must fill:#dbeafe,stroke:#1e40af
    classDef should fill:#fef3c7,stroke:#b45309
    classDef could fill:#f3f4f6,stroke:#6b7280
    classDef done fill:#dcfce7,stroke:#166534
    class M0 done
    class M1,M2,M3,M4,M5,M6,M7,M8 must
    class M9,M10,M11,M12 should
    class M13 could
```

### Machine à états visée en M7 (indicative)

```mermaid
stateDiagram-v2
    [*] --> Offline
    Offline --> Selecting: un uplink candidat devient disponible
    Selecting --> Active: hystérésis écoulée et uplink confirmé
    Selecting --> Offline: plus aucun candidat
    Active --> Switching: uplink courant perdu ou meilleur uplink stable
    Switching --> Active: route / bearer appliqués et vérifiés par Netlink
    Switching --> Offline: échec et aucun autre candidat
    Active --> Offline: tous les uplinks perdus
    note right of Active
      Active(Ethernet | WiFi | LTE)
      Préférence : Ethernet > WiFi > LTE
    end note
```

États à valider pendant M7. **Ne pas implémenter avant M7.**

---

## 18. Risques techniques

| # | Risque | Prob. | Impact | Mitigation |
|---|---|---|---|---|
| R1 | **Alimentation du modem LTE** : pics d'environ 2 A, alors que l'USB de la BBB est limité à environ 500 mA. Résultat : resets, déconnexions USB. | Élevée | Élevé | **Hub USB alimenté** commandé avec le modem (S4). Alimenter la BBB par le jack 5 V. |
| R2 | **Conflit avec le gestionnaire réseau de Debian** (ConnMan, NetworkManager ou systemd-networkd selon l'image) : routes réécrites, modem pris par un autre outil | Élevée | Élevé | Identifier l'outil actif (`systemctl list-units`). M7 en mode observe d'abord. Exclure les interfaces gérées par mini-NAD. Garder la console série (UART0). |
| R3 | **Sysroot sans libsystemd** (Bootlin 2020.08) : sd-bus impossible à linker en cross. **Bloquant dès M5.** | Certaine | Élevé | M5 : copier libs et headers depuis la cible (rsync de la sysroot) ou toolchain Debian armhf multiarch. M8 : SDK Buildroot. |
| R4 | **Écart de glibc** entre toolchain et Debian cible | Moyenne | Moyen | Compiler avec une glibc ≤ celle de la cible. Vérifier avec `objdump -T` / `ldd` sur la cible. |
| R5 | TSan inopérant sous WSL2 (constaté) | Certaine | Moyen | `setarch -R` ou `vm.mmap_rnd_bits=28`. À défaut, tests de concurrence sans TSan et revue attentive. **Ne pas y passer plus d'une séance.** |
| R6 | Perte de l'accès SSH en manipulant les routes | Moyenne | Élevé | Console série USB-TTL 3,3 V, mode observe, interface de management exclue de la politique |
| R7 | `ENOBUFS` Netlink sous rafale d'événements | Faible | Moyen | Re-dump complet en cas d'overflow. Stress test : COULD. |
| R8 | **Support PRU** dépendant du noyau : `rpmsg_pru` est issu du noyau TI, le support mainline est partiel | Moyenne | Moyen | Noyau TI (images BeagleBoard, et choix du noyau dans Buildroot). Valider l'exemple RPMsg echo du PRU Software Support Package **avant** d'écrire du code. |
| R9 | **Module kernel** : headers non alignés sur le noyau qui tourne | Moyenne | Moyen | Noyau Buildroot maîtrisé (M8 d'abord), ou `linux-headers-$(uname -r)` du dépôt BeagleBoard |
| R10 | Buildroot lent sous WSL si le build est fait sur `/mnt/c` | Moyenne | Moyen | Construire dans l'ext4 de WSL (`~/`), cache ccache, dossier de téléchargements partagé |
| R11 | `SCHED_FIFO` incontrôlé sur un CPU unique : système figé | Moyenne | Moyen | Garder le RT throttling (`sched_rt_runtime_us`), durée limitée, tester d'abord sur le PC |
| R12 | Modem non supporté ou nécessitant usb_modeswitch, SIM / APN, couverture | Moyenne | Élevé | Modèle bien supporté par ModemManager (par exemple famille Quectel EC25 / EG25 en QMI). Valider avec `mmcli` **avant** tout code (M5). |
| R13 | **Dérive de scope** (trop de labos, trop de tests, pas assez de daemon) | Élevée | Élevé | Critères de fin (§19), ordre de sacrifice (§23). M1 à M8 prioritaires sur tout le reste. |
| R14 | Confusion entre code personnel et code professionnel CM26 | Faible | Élevé | Aucun copier-coller. Concevoir à partir de la documentation publique (man pages, specs D-Bus, docs ModemManager). |

---

## 19. Critères de fin par milestone

Un milestone est **terminé** lorsque **tous** ses critères sont vérifiés et qu'une entrée de journal technique est écrite.

| Milestone | Critères de fin vérifiables |
|---|---|
| **M0** ✔ | Cross-build et exécution sur BBB ; gdbserver depuis CLion ; tests `FileDescriptor` et `NetworkInterface` verts ; ASan vert. *(TSan host à régler, voir R5.)* |
| **M1** | Le parser gère multi-messages, `RTM_NEWLINK`, `RTM_DELLINK`, `NLMSG_ERROR` et un attribut tronqué, **sans erreur ASan** ; ≥ 1 buffer capturé sur BBB en fixture ; `NetworkMonitor` ne contient plus de `std::cout` ni de parsing ; aucun type Linux dans `NetworkEvent` ; CMake sans doublons ; test de `reset()` sur le même FD. |
| **M2** | Le daemon tourne indéfiniment ; wlan0 déjà UP **avant** le démarrage est présent dans l'état ; `NetworkState` indexé par ifindex ; toggles wlan0 sans événement dupliqué ; `ENOBUFS` géré par re-dump (code présent, stress test non requis). |
| **M3** | `EventQueue` testée (plusieurs producteurs, `close()`), avec TSan si disponible ; SIGTERM pendant `recv()` : sortie propre en moins d'une seconde, code 0, thread joint ; session GDB cible documentée (threads, backtrace) ; un deadlock provoqué, observé, puis corrigé. |
| **M4** | Un seul thread principal en epoll pour Netlink + signalfd + eventfd ; **plus de thread Netlink** ; comparaison M3/M4 écrite ; `busctl` utilisé sur la BBB (introspection + monitor d'un signal) et noté au journal. |
| **M5** | `DBusConnection` RAII dans epoll ; au moins une propriété lue, un signal reçu et un appel asynchrone traité ; aucune fuite `sd_bus_message` (ASan) ; `mmcli -L` voit le modem. |
| **M6** | mini-NAD reçoit l'apparition et la disparition du modem (débranchement USB) et les changements de `State` ; `ModemEvent` dans le `std::variant` ; corrélation documentée entre `/Modem/N` côté D-Bus et `wwan0` côté Netlink. |
| **M7** | Tables de vérité `UplinkPolicy` vertes ; adresses et routes par défaut dans l'état (dump + événements) ; scénario cible : eth0 débranché → wlan0, wlan0 coupé → LTE, eth0 rebranché → retour après hystérésis ; temps de bascule mesuré ; décision A/B sur `NetworkInterface` prise ; accès console conservé. |
| **M8** | Image Buildroot bootant sur SD ; mini-NAD démarré par le service ; dbus et ModemManager présents, modem vu ; taille du rootfs connue ; chaîne Boot ROM → SPL → U-Boot → kernel + DT → rootfs → init → D-Bus → ModemManager → mini-NAD expliquée sans notes. |
| **M9** | `mini-nadctl status` répond ; client non autorisé rejeté (`SO_PEERCRED`) ; un uplink « UP mais sans Internet » est marqué non fonctionnel ; le worker s'arrête proprement pendant une sonde bloquée. |
| **M10** | Histogrammes de latence publiés (SCHED_OTHER vs FIFO, avec et sans charge) ; deadline misses comptés ; priority inversion reproduite puis corrigée par PI mutex ; conclusions chiffrées, sans prétention RTOS. |
| **M11** | Module chargé et déchargé sans fuite ; `poll()` user réveillé par un événement kernel ; IRQ GPIO observée ; registre MMIO lu et expliqué ; note écrite sur le chemin CPSW → `netif_carrier_off` → `RTM_NEWLINK`. |
| **M12** | Firmware PRU chargé par remoteproc ; echo RPMsg ; heartbeat manquant détecté (LED + `HardwareEvent`) ; jitter du heartbeat mesuré côté PRU. |
| **M13** | Selon l'extension choisie (par exemple recipe Yocto produisant une image avec mini-NAD actif). |

---

## 20. Compétences développées

Statut **au 2026-12-03**, basé sur le code présent (commit `6b662df`). Mettre à jour à chaque milestone terminé.

| Compétence | Milestones | Statut actuel |
|---|---|---|
| C++17 : RAII, move semantics, `noexcept`, `[[nodiscard]]` | M0, M1 | **IMPLEMENTED** (`FileDescriptor`) |
| `std::filesystem`, DI, fixtures GoogleTest, faux sysfs | M0 | **IMPLEMENTED** (`NetworkInterface`) |
| CMake moderne, sanitizers, toolchain croisée ARM | M0 | **IMPLEMENTED** (ASan ok, TSan bloqué par WSL) |
| Debug distant gdbserver / CLion | M0, M3 | **EXPERIMENTED** (session sur `recv()` ; threads pas encore) |
| rtnetlink (socket, groupe, `nlmsghdr`, `ifinfomsg`) | M0 → M2, M7 | **EXPERIMENTED** (prototype à 1 message, non testé) |
| Parsing binaire robuste | M1 | PLANNED |
| Modélisation d'état, état initial par dump, déduplication | M2 | PLANNED |
| `std::thread`, producer-consumer, mutex, condition_variable, atomic | M3, M9 | PLANNED |
| Clean shutdown, lifetime des threads, race conditions, deadlocks | M3 | PLANNED |
| epoll, signalfd, eventfd, timerfd | M4, M7 | PLANNED |
| D-Bus (client sd-bus) | M4 (busctl), M5 | PLANNED |
| ModemManager, modem LTE | M5, M6 | PLANNED |
| `std::variant` / `std::visit`, `std::optional` | M6, M7 | PLANNED |
| State machine, politique de bascule, routage Linux (métriques) | M7 | PLANNED |
| Buildroot : rootfs, kernel, Device Tree, boot | M8 | PLANNED |
| Unix domain sockets, `SO_PEERCRED` | M9 | PLANNED |
| systemd (unit, journald) | M7, M8 | PLANNED |
| Scheduling Linux, latence, jitter, priority inversion | M10 | PLANNED |
| Module kernel, char device, `poll`, `ioctl`, GPIO IRQ, MMIO | M11 | PLANNED |
| DMA (CPDMA / EDMA) | M11 | STUDY ONLY → STUDIED après lecture (EXPERIMENTED seulement si vraie manipulation) |
| PRU, remoteproc, RPMsg, C bare-metal | M12 | PLANNED |
| Fuzzing, Yocto | M13 | PLANNED (COULD) |
| FPGA, VxWorks | — | Non revendiqués. Seuls les concepts transférables sont mentionnés. |

---

## 21. Formulations CV

> **Règle stricte**
> - **IMPLEMENTED** : peut être écrit comme une réalisation.
> - **EXPERIMENTED** : doit être présenté explicitement comme prototype ou expérimentation.
> - **PLANNED** : **interdit** dans le CV.
> - **STUDIED** : discussion en entretien uniquement, jamais présenté comme expérience pratique.
>
> D-Bus, modem LTE, epoll, multithreading, scheduling, Buildroot, kernel et PRU **ne figurent pas** sur le CV tant que le critère de fin (§19) de leur milestone n'est pas vérifié.

### Utilisables aujourd'hui

| Statut | Formulation |
|---|---|
| **IMPLEMENTED** | « Projet personnel *mini-NAD* (BeagleBone Black, ARMv7) : chaîne de cross-compilation CMake, déploiement et debug distant gdbserver depuis CLion. » |
| **IMPLEMENTED** | « Conception d'un wrapper RAII move-only pour descripteurs de fichiers Linux, couvert par des tests unitaires GoogleTest (ownership, move, release). » |
| **IMPLEMENTED** | « Tests unitaires déterministes d'un accès sysfs par injection de dépendances et faux système de fichiers ; build host instrumenté ASan/UBSan. » |
| **EXPERIMENTED** | « Prototype de surveillance des interfaces réseau via rtnetlink (`NETLINK_ROUTE`, `RTMGRP_LINK`), validé sur cible. » |

### Modèles à activer plus tard (interdits tant que PLANNED)

| Statut | Formulation | Condition |
|---|---|---|
| PLANNED | « Daemon C++17 de supervision de connectivité basé sur rtnetlink : parser Netlink testé sur host, état initial par dump, modèle indexé par ifindex. » | M1 + M2 |
| PLANNED | « Concurrence producer-consumer (std::thread, mutex, condition_variable) avec arrêt propre, puis migration vers une event loop epoll / signalfd / eventfd. » | M3 + M4 |
| PLANNED | « Client D-Bus (sd-bus) intégré à une event loop epoll ; supervision d'un modem LTE USB via ModemManager (signaux, propriétés, appels asynchrones). » | M5 + M6 |
| PLANNED | « Politique de bascule Ethernet / Wi-Fi / LTE par machine à états avec hystérésis ; temps de bascule mesuré sur cible. » | M7 |
| PLANNED | « Image Linux embarquée Buildroot intégrant le daemon, D-Bus et ModemManager. » | M8 |
| PLANNED | « Mesure de latence et de jitter d'ordonnancement Linux (SCHED_OTHER / FIFO, charge CPU) ; priority inversion reproduite et corrigée par héritage de priorité. » | M10 |
| PLANNED | « Module kernel Linux minimal (character device, poll, ioctl, IRQ GPIO). » | M11 |
| PLANNED | « Firmware PRU en C (AM335x) de supervision par heartbeat, communiquant via RPMsg avec un daemon Linux. » | M12 |
| STUDIED | *(Pas de formulation CV.)* En entretien : « J'ai étudié le fonctionnement de CPDMA dans le driver CPSW. » | M11 |

---

## 22. Sujets d'entretien associés

| Milestone | Questions probables | Points clés à savoir expliquer |
|---|---|---|
| M0 | Pourquoi un wrapper RAII sur un `int` ? Pourquoi move-only ? Que se passe-t-il si `close()` échoue ? | Rule of 5 / 0, `noexcept` sur le move (garanties des conteneurs), double close, `EINTR` sur `close` sous Linux (ne pas réessayer) |
| M0 | Comment fonctionne le debug distant ? | gdbserver sur cible, symboles sur host, sysroot, `set sysroot`, binaire strippé ou non |
| M1 | Comment parser un message binaire venant du kernel en toute sécurité ? | Ne jamais faire confiance aux longueurs, alignement `NLMSG_ALIGN` / `RTA_ALIGN`, strict aliasing (`memcpy` vs `reinterpret_cast`), séparation I/O / parsing |
| M1 / M2 | Pourquoi rtnetlink plutôt que sysfs ou `ip monitor` ? | Événements push vs polling, contrat binaire stable, sysfs gardé hors de la source de vérité |
| M2 | Que se passe-t-il si le daemon démarre quand wlan0 est déjà UP ? Pourquoi `ifindex` ? | Abonnement puis dump, idempotence, renommage, `ENOBUFS` → re-dump |
| M3 | Expliquer producer-consumer. Pourquoi un prédicat sur `wait()` ? | Réveils parasites, lost wakeup, queue bornée et backpressure |
| M3 | Comment arrêter proprement un thread bloqué dans `recv()` ? | Un flag atomique ne suffit pas ; shutdown du socket, timeout, ou epoll + eventfd ; `join` vs `detach` |
| M3 | Comment détecter et diagnostiquer un deadlock ? | GDB `thread apply all bt`, ordre de verrouillage, `std::scoped_lock`, TSan (lock-order-inversion) |
| M4 | Différence entre epoll, threads et producer-consumer ? Pourquoi avoir supprimé le thread Netlink ? | §14.1 et raisonnement §14.2 ; monocœur = concurrence sans parallélisme ; level- vs edge-triggered |
| M4 | Pourquoi signalfd ? | Handlers async-signal-safe, signaux traités comme des événements, masque des signaux dans tous les threads |
| M5 | Expliquer D-Bus : service, object path, interface, propriété, signal | §7.2 ; system vs session bus ; policy ; appel synchrone vs asynchrone ; intégration du FD sd-bus dans epoll |
| M6 | Pourquoi rtnetlink **et** D-Bus ? | §7.1 : le kernel fait autorité sur les netdevs, ModemManager sur l'état radio et le bearer |
| M7 | Comment éviter le flapping entre uplinks ? Pourquoi séparer politique et machine à états ? | Hystérésis, hold-down timer, métriques de route vs suppression ; fonction pure, actions comme données |
| M8 | Décrire le boot de la BBB. Buildroot vs Yocto ? | ROM → MLO (SPL) → U-Boot → kernel + DTB → init → services ; rôle du Device Tree ; simplicité vs couches et échelle produit |
| M9 | Unix socket ou D-Bus pour un outil de contrôle ? « Interface UP » veut-il dire « Internet OK » ? | §7.5, `SOCK_SEQPACKET`, `SO_PEERCRED` ; carrier, adresse, route, DNS, `SO_BINDTODEVICE` |
| M10 | Linux est-il temps réel ? Qu'est-ce que la priority inversion ? | Soft RT, PREEMPT_RT, mesures chiffrées, RT throttling ; Mars Pathfinder, PI mutex ; `clock_nanosleep(TIMER_ABSTIME)` sans dérive |
| M11 | User space vs kernel space ; à quoi sert `volatile` ? Expliquer DMA | `copy_to_user`, `poll` + wait queue, top / bottom half ; `volatile` n'est ni atomique ni une barrière, `readl` / `writel` ; DMA : descripteurs → transfert → IRQ de complétion, cohérence de cache (STUDIED) |
| M12 | Pourquoi une PRU si on a Linux ? Comment corréler deux horloges ? | Déterminisme, indépendance vis-à-vis de l'OS, rôle de superviseur, **sans revendiquer FPGA ni RTOS** ; aller-retour, offset et dérive |
| Transverse | Qu'est-ce qui a été le plus difficile ? | **Répondre à partir du journal technique (§15.4)** |

---

## 23. Revue de réalisme

| Milestone | Valeur d'apprentissage | Valeur pro | Temps | Dépend de | Risque de dérive | Supprimable si le temps manque |
|---|---|---|---|---|---|---|
| M1 Parser | Élevée (binaire, sécurité mémoire, testabilité) | Élevée | 1 sem | M0 | Moyen (sur-tester le parser) | Fixture capturée multiple, cas exotiques |
| M2 État + dump | Élevée | Élevée | 1 sem | M1 | Faible | Test netns (remplacé par un test manuel cible) |
| M3 Threads | Élevée (concurrence réelle) | Élevée | 1 sem | M2 | Moyen (sur-généraliser la queue) | Politique « queue pleine » sophistiquée |
| M4 epoll | Élevée | Élevée | 1 sem | M3 | Faible | Appel sd-bus (reporté en M5) |
| M5 D-Bus | Élevée | **Très élevée** (proche CM26) | 1,5 sem | M4, R3 | Moyen (sysroot) | Appel asynchrone avancé |
| M6 Modem / MM | Élevée | **Très élevée** | 3 sem | M5, matériel | **Élevé** (matériel, SIM, alimentation) | Faux ModemManager (tester sur cible) |
| M7 Policy + SM | Élevée | Élevée | 3,5 sem | M6 | **Élevé** (cas limites infinis) | Mode act LTE complet (garder l'observe) ; systemd sur Debian |
| M8 Buildroot | Élevée | **Très élevée** | 3 sem | M7 | Moyen (temps de build, configs) | Optimisation de taille, rootfs read-only |
| M9 ctl + Health | Moyenne | Moyenne | 2,5 sem | M7 | Moyen | HealthMonitor complet (garder ctl `status`) |
| M10 rt-lab | Élevée (temps réel) | Élevée pour les postes RT | 2 sem | M0 | Moyen (benchmarks sans fin) | Comparaison PREEMPT_RT, SCHED_RR |
| M11 Kernel lab | Élevée | Moyenne à élevée | 2 sem | M8 | **Élevé** | IRQ kernel, MMIO via `ioremap` (garder char device + `poll` + lecture CPSW) |
| M12 PRU | Moyenne à élevée | Moyenne (niche) | 2,5 sem | M8 | **Élevé** (toolchain, noyau TI) | Timestamp IEP, mesure de jitter (garder heartbeat) |
| M13 COULD | Variable | Faible à moyenne | — | M8 | Élevé | Tout |

### Ordre de sacrifice si le temps diminue

À sacrifier **en premier**, dans cet ordre :

1. **Yocto** (M13)
2. **Fuzzing avancé** et tests de charge (M13)
3. **POSIX mqueue / shm** (M13)
4. **Persistance complexe** (config, métriques) (M13)
5. **DMA avancé** (rester STUDY ONLY)
6. **Kernel lab approfondi** (M11 réduit à char device + `poll` + lecture du driver CPSW)
7. **PRU approfondie** (M12 réduit à remoteproc + RPMsg echo + heartbeat)
8. Puis M9 (HealthMonitor), puis M10 (réduit à tâche périodique + jitter + priority inversion)

**Jamais sacrifiés** : M1 à M8, c'est-à-dire **C++ / Linux / networking / concurrence / D-Bus / modem / Buildroot**.

---

*Ce document décrit une intention et un plan. Les sections « Architecture actuelle » et « Compétences développées » doivent rester factuelles et être mises à jour après chaque milestone.*
