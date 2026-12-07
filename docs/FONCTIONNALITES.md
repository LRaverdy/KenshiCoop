# État des fonctionnalités

État au 9 octobre 2026 (dernier commit : `c5ba75a`, plus le travail en cours décrit à la fin).
Chaque section dit ce que voit le joueur, comment ça marche en deux mots, et les limites connues.

| Symbole | Sens |
|---|---|
| ✅ | vérifié (suite de tests automatique, expérience du harnais ou partie réelle) |
| 🟡 | implémenté, reste à vérifier en jeu |
| 🔧 | en cours d'écriture |
| ❌ | pas encore fait |

Principe général : **l'hôte est seul à simuler**. Les clients jouent dans une copie du monde de
l'hôte et n'ont ni IA, ni dégâts, ni décisions propres : tout ce que leur jeu voudrait décider
seul est refusé par des hooks, et tout ce qui compte arrive de l'hôte (voir
[ARCHITECTURE.md](ARCHITECTURE.md)).

Résultats de la suite automatique (`python tools/coop_test.py suite`, détail dans [TESTS.md](TESTS.md)) :
- 9 oct., 19 h 05 : **31/32** (seul échec : retirer les ordres permanents, corrigé depuis) ;
- 9 oct., 19 h 34 : **26/32**. Pendant ce test, des pillards ont attaqué l'escouade dans la
  sauvegarde, ce qui fausse 5 des 6 échecs (orientation et horloge d'animation à vitesse 3, TP
  admin sur un personnage à terre, positions finales). Le 6ᵉ a révélé un vrai bug (KO côté
  client), en cours de correction (voir « En cours »).

---

## Rejoindre une partie

### Connexion et transfert du monde ✅
- **Le joueur** rejoint depuis le menu principal ou depuis une partie chargée (fenêtre
  Multijoueur, Ctrl+Shift+M). L'hôte se met en pause le temps de l'arrivée. Le client télécharge
  le monde de l'hôte (barre de progression) et le charge tout seul.
- **Fonctionnement** : l'hôte gèle son monde, le sauvegarde dans l'emplacement `KenshiCoopHost`,
  le compresse (XPRESS Huffman de Windows, depuis 0.3.1) puis envoie les fichiers par morceaux de
  16 Ko. Le client les décompresse, les écrit dans `KenshiCoopJoin` (un deuxième jeu sur le même
  PC : `KenshiCoopJoin2`…), les charge, puis vérifie l'empreinte du monde (les handles de
  l'escouade). Il annonce ensuite `Ready` et reçoit tous les personnages. Le journal de l'hôte
  donne la durée de chaque étape (sauvegarde, transfert avec débit, chargement, éditeur).
- **Contrôles** à la connexion :
  - version du protocole ;
  - même `kenshi_x64.exe` (SHA-256) ;
  - même `data\mods.cfg` (mêmes mods, même ordre) ;
  - nom valide ;
  - place libre (8 joueurs au plus, hôte compris).
- **Garde-fous** :
  - l'hôte reste en pause même si quelqu'un appuie sur lecture pendant une arrivée ;
  - **arrivées simultanées** (0.3.1) : tous les joueurs qui arrivent ensemble téléchargent et
    chargent le monde **en même temps** (une sauvegarde pour tous ceux qui attendent, avec leurs
    persos et ceux des précédents) ; seul l'**éditeur de personnage** passe un joueur à la fois.
    Les autres attendent dans le monde (en pause) et voient leur place (« Création de ton
    personnage : position 2/3 — Joueur2 crée le sien, chacun son tour… »). L'hôte voit les
    arrivées dans son panneau. Un joueur qui part ou plante pendant son tour d'éditeur passe la
    main. 🟡 night-join : ce texte est aussi au milieu de l'écran, avec « La partie est en pause pour
    tout le monde pendant que X crée son personnage. Ton éditeur de personnage s'ouvrira tout seul à
    ton tour. », même panneau caché ; l'éditeur ouvert après une longue attente en pause met bien sa
    scène en place (16/10 : Geoffrey bloqué 2 min 30 sur « un désert » ; expérience `nj_editorqueue`
    pas encore lancée) ;
  - un joueur parti **avant d'avoir fermé l'éditeur** (jeu planté pendant le chargement, resync)
    retrouve l'éditeur à son retour, sur le même perso (night-join : aussi après un redémarrage de
    la session de l'hôte) ; un perso neuf n'est fait que si le sien est mort ou absent de ce monde
    (pas s'il est captif), et le joueur lit pourquoi ;
  - délais : 120 s pour la sauvegarde de l'hôte, 300 s pour recevoir le monde depuis l'arrivée,
    puis 300 s pour le charger.
- **Limites** : tous les joueurs doivent avoir la même version de Kenshi (1.0.68 Steam) et les
  mêmes mods.

### Jouer via Steam ✅ — par IP ✅
- **Le joueur** voit ses amis Steam qui hébergent dans la fenêtre Multijoueur (bouton
  **Rejoindre**). Il peut aussi passer par « Rejoindre la partie » dans la liste d'amis Steam, ou
  coller le code Steam de l'hôte. Rien à ouvrir sur la box.
- **Fonctionnement** : le trafic UDP de la session passe par le P2P de Steam
  (`ISteamNetworking`, relayé par les serveurs Steam au besoin). La présence enrichie
  (`kc_host`, `connect`) annonce la partie aux amis. Par IP, l'hôte doit ouvrir le port UDP
  27960 (ou utiliser un VPN de jeu).
- Testé en vraie partie entre amis le 9 octobre.

### Partie à 4 joueurs ✅
- Expérience `four` du harnais (1 hôte + 3 clients, 9 oct., 15 h 37) :
  - aucun écart de santé, de combat ni d'inventaire, entre l'hôte et chaque client comme entre
    clients ;
  - positions identiques à 0,01 près hors combat ;
  - écarts de plusieurs dizaines d'unités sur les corps tombés après un combat. Ce test date
    d'avant les correctifs de la soirée : à refaire.

### Un personnage par joueur, éditeur de personnage ✅
- **Le joueur** qui rejoint pour la première fois reçoit un personnage à son nom dans l'escouade
  de l'hôte, et l'éditeur de personnage de Kenshi s'ouvre chez lui : race, sexe, visage, cheveux,
  curseurs et nom. **Toute la partie est en pause** pendant qu'il le crée (10 minutes au plus).
  À la validation, tout le monde voit le résultat. Le bouton « Modifier mon personnage » de la
  fenêtre Multijoueur rouvre l'éditeur.
- **Fonctionnement** :
  - l'hôte crée la recrue avant de sauvegarder le monde pour le joueur (même espèce que le premier
    membre de l'escouade) ;
  - le client ouvre `ForgottenGUI::showCharacterEditor` en mode « debug » (race et sexe
    modifiables, rien de tiré au hasard) ;
  - à la validation (hook `closeCharacterEditor`), toutes les valeurs d'apparence et le nom vont à
    l'hôte, qui les applique et les renvoie aux autres joueurs.
- Vérifié par la suite (« arrivée », « création de perso : pause pendant l'édition / levée à la
  validation »).

### Reconnexion : on retrouve son personnage ✅
- **Le joueur** qui revient, même sous un autre nom, retrouve le même personnage. S'il relance
  son jeu avant que l'ancienne connexion ait expiré, la nouvelle remplace l'ancienne : pas de
  personnage en double.
- **Fonctionnement** : le client envoie son identifiant Steam. L'hôte tient
  `KenshiCoop-players.txt` (dossier de Kenshi), une ligne par compte :
  `<steamId> <handle du perso> <nom>`. À défaut, il prend un membre de l'escouade qui porte le
  nom du joueur et n'appartient à aucun autre compte ; sinon il crée un nouveau personnage.
- Vérifié par la suite (« reconnexion »).
- 🟡 **night-join (0.3.5, tests unitaires ; expériences `nj_squadback`, `nj_quickload`, `nj_captive`,
  `nj_editorleft` pas encore lancées)** : le fichier note maintenant **chaque** perso d'un joueur
  (son perso, ses recrues, esclaves libérés, persos donnés par l'hôte, le perso de son éditeur pas
  fini), suit les nouveaux handles que Kenshi leur donne (changement d'escouade, capture) en gardant
  l'ancien pour une sauvegarde plus ancienne. Au retour (plantage, resync, session de l'hôte relancée,
  sauvegarde rechargée), le joueur retrouve **toutes** ses escouades. Son perso capturé (cage,
  chaînes, esclave, peine) ou dans une autre de ses escouades reste le sien ; un perso neuf n'est
  fait que si le sien est mort ou absent de ce monde, et le joueur lit pourquoi ; l'ancienne ligne
  reste. Le perso dont l'éditeur n'a pas été fini reste réservé à son joueur (l'éditeur rouvre à son
  retour, même après un redémarrage de la session) ; Ctrl+Shift+G et `give` ne donnent jamais le
  perso d'un joueur, ni celui de son éditeur, à un autre (« X est le personnage de Y : il lui reste
  réservé. »). Seul son perso principal le plus récent est réservé : un ancien (23/10 : Geoffrey,
  avant « plopette ») se donne comme les autres.
- 🟡 **L'hôte charge une autre sauvegarde** (night-join) : chaque joueur dans le monde lit « L'hôte a
  chargé une autre partie : rechargement de son monde... » et recharge le nouveau monde (resync) ; un
  joueur en train d'arriver reçoit le nouveau. L'hôte qui quitte sa partie (menu) : « L'hôte a quitté
  sa partie (menu ou chargement) : la session est terminée. »

### Client qui plante ou perd la connexion 🟡 (tests unitaires ; test en jeu `crashrejoin` pas encore lancé)
- **L'hôte** voit partir un client planté (jeu tué, réseau coupé) en 5 à 15 s. Un client dont le
  jeu est **figé** (chargement d'une zone, sauvegarde) n'est pas coupé : un fil de maintien répond
  au réseau à la place du jeu figé, jusqu'à 90 s.
- **Ses personnages** reviennent à l'hôte, s'arrêtent là où ils sont (marche, tâche et ramassage en
  cours abandonnés ; ils se défendent toujours ; un corps porté reste porté). Ce que le joueur avait
  demandé et qui n'est pas encore fait est jeté (ordres, échanges d'inventaire, poses de
  bâtiments, portes, conteneurs en route). Les fenêtres de conteneur et de commerce qu'il avait
  ouvertes sont libérées ; la pause « X crée son personnage » est levée.
- **Il revient** (même compte Steam ; sans Steam : même nom, ancienne connexion muette depuis 2 s) :
  il garde son nom, retrouve son personnage et ceux qu'il commandait (sous les mêmes netIds, même
  si Kenshi leur a donné un nouveau handle entre-temps), dans leur état actuel chez l'hôte. S'il revient avant que l'hôte ait vu la coupure, la nouvelle connexion remplace
  l'ancienne aussitôt.
- **Côté client**, rien de persistant n'est abîmé : le monde de l'hôte n'est chargé que dans
  l'emplacement `KenshiCoopJoin` (vidé à chaque arrivée), et le jeu du client **ne sauvegarde pas**
  pendant une session (sauvegarde, sauvegarde rapide, sauvegarde automatique refusées : elles
  écriraient le monde de l'hôte sur une partie du joueur).

---

## Personnages

### Positions, déplacements, allure ✅
- **Le joueur** voit chaque personnage au même endroit que chez l'hôte, qui marche ou court comme
  chez l'hôte.
- **Fonctionnement** :
  - instantanés (snapshots) 20 fois par seconde ;
  - le client rend chaque perso avec son propre retard (50 ms + l'intervalle moyen entre deux
    positions différentes reçues, 0,45 s au plus) : un PNJ que l'hôte ne bouge que quelques fois
    par seconde (loin de l'escouade de l'hôte) glisse en continu au lieu de s'arrêter puis sauter ;
    après le dernier instantané, un marcheur continue 0,25 s au plus sur sa lancée ;
  - la locomotion du jeu anime le personnage vers la destination de l'hôte (redonnée si la copie
    va ailleurs), et sa position est tirée en continu vers celle de l'hôte, sans dépendre des
    images par seconde ; en marchant, jamais en arrière contre sa marche (plus de « moonwalk ») ;
  - au-delà de `snap_distance` (15 unités par défaut), téléportation directe.
- **Mesuré** : personnages immobiles exacts à 0,01 unité près (1 unité ≈ 10 cm).

### Orientation ✅ (vitesse 1) — 🟡 (vitesse 3)
- La suite compare maintenant la rotation du corps (ce que voient les joueurs) et ignore les
  échantillons en combat ou à terre : l'échec à 178° venait d'un personnage pris dans l'attaque des
  pillards. Le compteur de l'horloge d'animation ne compte plus les personnages en combat ou à
  terre (leur horloge est toujours corrigée).
- **Le joueur** voit un personnage qui marche regarder dans le même sens que chez l'hôte. Ce
  bug, signalé par les amis, est corrigé.
- **Fonctionnement** : le client impose la direction de l'hôte :
  - exactement à l'arrêt et en combat ;
  - en marchant, dès que l'écart dépasse environ 25°, mais seulement si cette direction s'accorde
    (à 45° près) avec le sens où le perso de l'hôte va vraiment ; sinon il fait face à ce sens :
    une marche n'est jamais jouée de dos (correctif 0.3.1, non revérifié en jeu) ;
  - en combat, le hook `combatMovementUpdate` remplace en plus la direction que le jeu du client
    calcule.
- **Mesures de la suite** :
  - vitesse 1 : pire écart 2° (19 h 05) et 13° (19 h 34) ;
  - vitesse 3 : 6° à 19 h 05 ; échec à 178° à 19 h 34, pendant l'attaque de pillards. À relancer.
  - échecs intermittents jusqu'à 180° hors combat : la copie pouvait marcher vers une autre
    destination que celle de l'hôte (destination redonnée seulement quand celle de l'hôte
    changeait) pendant que le rappel la tirait dans l'autre sens. Correctif 0.3.1 (vérification
    de la destination toutes les 0,5 s, direction du déplacement réel) non revérifié en jeu.

### Animations ✅
- **Le joueur** voit les mêmes coups, parades, esquives, actions (s'asseoir, soigner…), trébuchés,
  armes en main et gardes que chez l'hôte. Le cycle de marche est en phase.
- **Fonctionnement** :
  - événements d'animation (fiables) ;
  - plus, 15 fois par seconde, la liste de tout ce que joue chaque personnage à moins de 150 m
    d'un membre de l'escouade (nom, temps, poids, vitesse) ;
  - le client ne choisit plus d'animation pour ces personnages : il joue celles de l'hôte ;
  - l'horloge des cycles de marche se recale en douceur : saut seulement si l'écart est grand,
    sinon 10 % de l'écart par image ;
  - les chiffres de dégâts de l'hôte s'affichent aussi chez les clients.
- **Mesures** : horloge corrigée sur 1 image sur 15 000 à vitesse 1 (suite de 19 h 05 : 2 sur
  14 466). À vitesse 3, 168 sur 17 882 à 19 h 05, mais 4 % à 19 h 34, pendant le combat.

### PNJ bloqué chez le client (mur, porte, autre étage) 🟡 implémenté, à vérifier en jeu
> **Désactivé** dans le code (`world.cpp` `kStuckDetection = false`).
- **Le joueur** ne voit plus un PNJ coincé dans une maison chez lui alors qu'il se bat dehors chez
  l'hôte.
- **Fonctionnement** : le client suit la progression de chaque personnage vers la position de
  l'hôte. Si l'écart reste au-dessus de 3 unités (× la vitesse du jeu) sans diminuer d'au moins
  20 % pendant 1 s (un mur, une porte fermée ou un autre étage bloque la marche et le rappel), il
  le téléporte exactement à la position de l'hôte, combat compris. Les personnages à terre ne sont
  pas concernés (ragdoll). Ligne de journal `stuck: ... put there`.
- Test : expérience `stuck` (la copie d'un PNJ est poussée dans un mur ou sous le sol chez le
  client seulement).

### Combat au corps à corps ✅ — désynchro signalée 🟡
- **Le joueur** voit chaque combattant attaquer la même cible que chez l'hôte. Les coups sont
  animés localement, l'issue (blessures, KO, mort) vient de l'hôte.
- **Fonctionnement** : la cible de combat voyage dans les instantanés, et le client engage la
  même cible (`initCombatMode`).
- **Limite signalée par les amis** : un PNJ bloqué dans une maison chez un client alors qu'il
  était dehors chez l'hôte. Pas encore reproduit ni corrigé.

### Santé, K.-O., mort ✅ (un correctif en cours 🔧)
- Un personnage dans un lit ou une cage (le sommeil est un K.-O.) reçoit seulement l'état
  inconscient chez le client, jamais la chute qui le sortirait de là ; idem s'il est porté.
- **Lits la nuit (0.3.5, branche night-posture, à vérifier en jeu : `nightbeds`)** : le jeu du client
  ne couche plus lui-même les PNJ de l'hôte dans le lit de son choix (les tâches de la sauvegarde) ;
  seul le lit de l'hôte compte. Avant, ~2 650 lignes « au lit / sorti du lit » par soirée chez un
  client (16/10).
- **Le joueur** voit chaque blessure de membre, saignement, faim, K.-O. et mort comme chez l'hôte.
  Un personnage tombe là où celui de l'hôte est tombé. Un corps couché à plus de 20 unités de
  celui de l'hôte est relevé et recouché (2 fois par minute au plus, 10 s d'écart) : il est remis
  debout d'autant en deçà du corps de l'hôte que sa chute précédente l'avait porté loin de ses
  pieds (sinon il retombait chaque fois au même écart, 7 à 12 unités pour un humain, ~75 pour une
  grosse bête). Non revérifié en jeu.
- **Captifs (0.3.1)** : un perso porté, enchaîné, en cage, dans un lit, prisonnier ou esclave
  (chez le client ou chez l'hôte) garde la pose que lui donne le jeu : la synchro de posture ne
  le fait plus ni tomber ni relever. Avant, les captifs de nass4 tombaient, se rasseyaient et
  retombaient toutes les 2 s (session du 10/10). Par corps : 4 chutes par minute au plus, et
  plus rien pendant la minute après deux chutes de suite qui ne tiennent pas. Un PNJ K.-O. chez
  l'hôte tombe inconscient chez le client (le jeu local ne le relève plus). Non revérifié en jeu.
- **Réveil après un K.-O. (0.3.5, branche night-posture, à vérifier en jeu : `kowake`)** : un perso
  que l'hôte relève se relève chez tout le monde, PNJ compris, aussi un esclave évadé ou un prisonnier
  qui marche librement (seuls la cage, le lit, les chaînes et le portage tiennent la pose, et ce que
  dit l'hôte l'emporte sur les restes de la copie) ; une copie inconsciente sans ragdoll est relevée
  aussi. Avant, plopette restait au sol chez tous les clients pendant que l'hôte le faisait marcher
  (16/10). Une copie qui reste à terre alors que l'hôte a la sienne debout est écrite au journal avec
  la raison.
- **Le corps suit son nom après un K.-O. (0.3.15, `kobody`)** : chez un client, une copie relevée par le mod
  n'avait plus de personnage physique Havok (la chute le détruit, seule la relevée du jeu le recrée) : le perso
  (et son nom) avançait, son corps restait où il gisait. `kenshi::StandUp` le recrée maintenant.
- **Cadavres (0.3.1)** : un corps mort chez l'hôte reste mort et couché chez les clients, pour
  toujours : jamais relevé, jamais ranimé par la synchro de santé ; sa doublure recréée (zone
  déchargée puis rechargée) revient morte et couchée ; posé par son porteur, il tombe directement.
  Avant, tous les cadavres finissaient debout chez les clients au bout d'un moment. Non revérifié
  en jeu.
- **Fonctionnement** :
  - les valeurs de santé partent 5 fois par seconde ;
  - le client les réimpose toutes les 0,25 s, parce que sa simulation locale (saignement,
    soins) les fait dériver ;
  - les clients ne décident jamais seuls d'un dégât, d'un K.-O., d'une chute ou d'une mort : les
    hooks les refusent.
- **En cours** : le K.-O. imposé par l'hôte n'armait côté client qu'un minuteur, que les valeurs
  de l'hôte écrasaient aussitôt. Le personnage restait debout quelques secondes. Le client impose
  désormais l'état inconscient et la chute directement (pas encore commité ni testé).

### Porter un corps ✅
- **Le joueur** voit le même corps sur la même épaule partout. Un client ne peut pas ramasser un
  corps lui-même : c'est l'hôte qui exécute l'ordre « porter ».
- Vérifié par la suite (« porter ») et par `coop_test.py carry` (épaule, puis pose sans projection).
- **Corps posé, puis debout chez l'hôte (0.3.4, à vérifier en jeu)** : chez le client, un corps n'est
  plus tenu pour « porté » que tant qu'un perso local le porte vraiment (vérifié chaque seconde ;
  sinon « is on nobody's shoulder here any more: let go ») ; un corps posé qui joue encore l'animation
  « porté » 2 s plus tard la perd (« still played the "being carried" animation … switched off ») ;
  une copie que l'hôte a debout et qui reste à terre malgré 3 relevages est signalée avec ce qui la
  tient (ragdoll, inconscient, lit) ; commande de test `posturecheck` (aucune copie debout chez l'hôte
  ne doit être couchée, au lit ou « portée » par personne). Pistes du « le nom bouge mais pas le
  corps » et de Meow invisible (12/10 : rob l'avait portée hors de son sac de couchage puis posée).
- **Limite** : le mod n'ajoute aucun garde-fou propre, par exemple contre le fait de porter
  quelqu'un qui en porte un autre (signalé par les amis). Ce sont les règles du jeu de l'hôte qui
  s'appliquent. À vérifier en jeu.

### Population de PNJ, cadavres ✅
- **Le joueur** voit les mêmes PNJ que l'hôte, y compris ceux apparus après la sauvegarde
  (escouades errantes, renforts). Les corps restent au même endroit et se fouillent.
- **Fonctionnement** :
  - un PNJ absent chez le client est recréé à partir de son modèle et de sa faction ;
  - un PNJ que le jeu du client crée de lui-même remplace un PNJ manquant de même type (PNJ
    uniques), sinon il est retiré ;
  - les cadavres à moins de 1000 unités d'un joueur restent synchronisés ;
  - un remplaçant que le jeu du client a supprimé (mort, zone déchargée) est recréé (fix G6).

### Étages dans les bâtiments 🟡 implémenté, à vérifier en jeu
- **Le joueur** voit l'étage affiché (toits, étages cachés) suivre son perso qui entre dans un
  bâtiment, monte ou descend, comme en solo, sans forcer la vue à la main.
- **Fonctionnement** (0.3.1) : la vue suit le perso « suivi » du jeu (`PlayerInterface+0x270`),
  pas la sélection ; chaque image le jeu compare l'étage de ce perso (calculé par le jeu depuis
  la surface sous ses pieds) au dernier vu et affiche le nouveau. Le jeu d'un client gardait le
  perso suivi de la partie chargée (celui de l'hôte) : le client le pointe sur un des siens (le
  sélectionné d'abord), sans bouger la caméra ; un double appui sur la touche d'escouade ou un
  portrait reste le choix du joueur. L'hôte envoie toujours l'étage de chaque perso (message 71).
  De la 0.3.0 à la 0.3.3 le client ne l'appliquait plus (écriture brute : le jeu remettait sa valeur
  et un client a planté après une rafale d'écritures). 0.3.4 : une copie qui se trouve à un autre
  étage que le perso de l'hôte (même place, plus de 20 unités plus haut ou plus bas : une doublure
  créée à l'étage reste au rez-de-chaussée, 83 unités plus bas dans `farfps`) est replacée par la
  fonction du jeu (`_setPositionAndTeleport` avec l'étage), à la place de l'hôte, 3 fois au plus par
  valeur. Expérience `floor`, point « positions identiques » de `farfps`.
- **Caméra libre** (0.3.2) : ce perso suivi est aussi celui que la caméra suit, et le jeu le lâche
  dès que le joueur bouge la caméra. Le mod 0.3.1 le reprenait toutes les 0,5 s : la caméra d'un
  client « allait partout ». Il n'est plus posé qu'une fois après le chargement (ou s'il revient sur
  le perso de la sauvegarde de l'hôte) ; ensuite la caméra est au joueur. Les toits au-dessus du perso
  sélectionné restent cachés à l'intérieur. Expérience `camfocus`.

---

## Escouade et progression

### Escouades ✅
- **Le joueur** voit les mêmes escouades, avec les mêmes noms et le même ordre, chez tout le
  monde. Un client qui glisse son portrait vers une autre escouade le demande à l'hôte. Les
  personnages des autres joueurs ne bougent pas.
- L'hôte organise les escouades de tout le monde.
- Vérifié avec l'expérience `squads`, puis confirmé en jeu.
- ⚠ Les deux points « escouades » de la suite passent aujourd'hui sans rien tester : ils
  utilisent un mauvais nom de personnage (voir [TESTS.md](TESTS.md)).

### Fenêtre Escouade 🟡 (tests unitaires ; expérience `squadui` pas encore lancée en jeu)
- **Le joueur** voit chez tout le monde les mêmes escouades, avec les mêmes noms, dans le même
  ordre, les escouades vides comprises, le même chef (le premier portrait) et les mêmes noms de
  personnages. Tout ce qu'il fait dans la fenêtre Escouade passe par l'hôte :
  - déposer ou échanger un portrait (changer d'escouade, devenir chef) : **seulement ses propres
    persos** ;
  - renommer une escouade, la glisser (ordre des escouades), la retirer (croix) : une escouade qui
    contient un de ses persos, ou vide ; retirer : seulement une escouade vide, jamais la dernière.
    Deux escouades voisines échangées (la sienne remontée = celle d'à côté descendue) : c'est la
    sienne qui est demandée à l'hôte ;
  - créer une escouade (bouton « nouvelle escouade ») ;
  - renommer son personnage (fenêtre du personnage) ; le perso d'un autre garde son nom.
- **Conflits** : l'hôte exécute les demandes une par une, dans l'ordre où elles arrivent ; la
  dernière gagne et tout le monde reçoit le résultat. Un nom en cours de frappe reste affiché jusqu'à
  la réponse de l'hôte ; un refus remet le nom de l'hôte, avec un message en français.
- L'hôte organise toujours les escouades de tout le monde (il peut déplacer n'importe quel perso).

### Réglages d'IA de chaque personnage 🟡 (tests unitaires ; `squadui` à lancer)
- **Concerne** : passif, bloquer, tenir la position, narguer, furtif, distance, « tâches » (bouton
  JOBS, la permanence des tâches : ordre 15), allure (courir / trottiner / marcher / vitesse du
  groupe), style de combat (attaque / défense / esquive), boutons MEDIC et SECOURS (tâches
  permanentes 58 et 148), liste et ordre des tâches (panneau Tâches).
- **Qui** : le joueur du personnage ; les autres voient le résultat en direct. Les **recrues à
  personne** (persos de l'hôte jamais donnés à un joueur, l'avatar de l'hôte excepté) : l'hôte et
  **n'importe quel joueur** ; la dernière demande que l'hôte exécute gagne. Pour qu'une recrue ne
  soit plus à tout le monde, l'hôte la donne (console `give`, à lui-même compris).
- **Valeur, pas bascule** : un clic envoie la valeur voulue ; deux joueurs qui cliquent en même
  temps finissent sur la même valeur partout.
- **Affiché tout de suite chez le client (v0.3.4)** : un bouton de la barre (JOBS, passif, bloquer,
  tenir, narguer, distance) change aussitôt sur la copie du client et y reste 3 s quoi que disent les
  modes de l'hôte (1 fois par seconde) ; ensuite l'état de l'hôte s'applique (un refus revient donc
  en arrière). Un second clic part de ce que voit le joueur : avant, deux clics rapides sur JOBS
  envoyaient deux fois la même valeur calculée sur l'ancien état de l'hôte (rob, 12/10).
- **Tâches** : la liste de l'hôte, avec la cible de chaque tâche, est reconstruite chez chaque
  client (ajouts compris) dans le même ordre (v0.3.4 : remise en ordre par rang dans la liste de
  l'hôte, juste même quand une cible n'est pas encore chargée chez le client). Une croix ou un
  glisser fait dans le panneau du client s'y voit aussitôt ; les listes de l'hôte attendent 3 s
  avant de s'appliquer à ce perso (plus de retour en arrière le temps que l'hôte le fasse).
- **Panneau Tâches à jour tout de suite** (v0.3.4) : quand la liste du perso affiché change ailleurs
  que dans le panneau, le panneau suit dans l'image, sans recliquer sur le perso. Cela couvre le
  travail montré d'avance chez le client, la liste de l'hôte recopiée chez le client, et chez l'hôte
  l'ordre d'un client sur un perso que l'hôte a sélectionné. Une bascule JOBS remet aussi les lignes
  actives ou grisées et les boutons. Avant, il fallait cliquer sur un autre perso puis revenir. Le mod
  lance la reconstruction du jeu lui-même, jamais pendant un glisser (bouton gauche enfoncé). Partie
  solo non touchée. Journal « jobs panel: rebuilt for … ». Expérience `clientjobs` (commande
  `jobspanel`).
- **« Attribuer à »** : donner un personnage à un joueur reste réservé à l'hôte (console `give`,
  raccourci) ; tout le monde voit le nouveau propriétaire (`Bind`).
- **Pas dans Kenshi 1.0.68** : il n'existe pas de case « fuir / se replier à faible santé » ni
  « s'équiper tout seul » dans l'interface ; ces comportements sont décidés par l'IA, chez l'hôte.

### Fiches de personnage 🟡
- **Le joueur** voit chez tout le monde : le nom (`SquadState`), les compétences et attributs
  (`Progress`), la santé de chaque membre, le sang, la faim (`Vitals`), les ordres permanents et le
  style (`Progress`). Les barres de la fenêtre de stats sont calculées par le jeu à partir de ces
  valeurs. Kenshi n'a pas de « traits » de personnage dans cette version.

### Ordres permanents et style de combat ✅
- **Concerne** : furtif, bloquer, tenir la position, passif, narguer, poursuivre, distance ;
  attaque / défense / esquive.
- **Le joueur** voit les mêmes cases cochées partout. Le jeu du client ne peut plus les changer
  seul (avant, un personnage passait parfois en furtif tout seul).
- **Marche furtive (0.3.5, branche night-posture, à vérifier en jeu : `sneakwatch`)** : un perso
  accroupi chez l'hôte l'est chez tout le monde (état de furtivité de l'hôte imposé aux copies : marche
  et icône). Si l'hôte ne fait pas marcher accroupi un perso qui a l'ordre de furtivité, son journal
  l'écrit (« walks without sneaking on the host »).
- Vérifié par la suite (« modes »).

### Compétences, expérience, argent ✅
- **Le joueur** voit les mêmes niveaux et les mêmes cats partout. Les clients ne gagnent pas
  d'expérience eux-mêmes : tout gain passe par `increaseStat`, refusé chez eux, et les valeurs de
  l'hôte arrivent chaque seconde.
- Vérifié par la suite (« XP », « argent »).
- Apprendre en travaillant (construire, fabriquer, rechercher, miner, cultiver, cuisiner) : le
  gain est calculé une seule fois, chez l'hôte ; ses 34 compétences arrivent chez le client (science,
  ingénierie, forge d'armes et d'armures, arbalètes, travail de force, agriculture, cuisine
  comprises). Le client annonce lui-même les passages de niveau de ses persos (« * Nom : Science 5
  -> 6 »), son jeu n'en faisant plus. 🟡 annonce à vérifier en jeu.

---

## Dialogues

### Bulles de dialogue ✅
- **Le joueur** voit, chez tout le monde, ce qu'un personnage dit à voix haute.
- Vérifié par la suite.

### Conversations ✅ / 🟡 (audit du 10/10 : expérience `dialogue` pas encore lancée en jeu)
- **Le joueur** voit la fenêtre de conversation de son personnage s'ouvrir **chez lui seulement**
  (fenêtre de l'overlay) : texte, puis réponses numérotées, et un bouton « Partir ». Qu'il ait parlé
  le premier (clic droit « parler ») ou qu'un PNJ l'aborde. Sa réponse part à l'hôte, qui fait
  avancer la conversation avec le code du jeu (`Dialogue::replyClicked`).
- **Fonctionnement** : toutes les conversations se déroulent dans le monde de l'hôte. Les clients
  ne montrent jamais la fenêtre de dialogue du jeu, et leur jeu ne décide rien (`sendEvent`,
  `startConversation`, `_doActions` refusés chez eux).
- Vérifié en ville (`kctest_town`, conversation avec le chef des voleurs Shinobi).

**Qui parle.** L'ordre « parler » d'un client nomme son personnage ; l'hôte vérifie qu'il est à ce
joueur (contrôle central) puis le donne à **ce personnage seul** (sécurité des acteurs : jamais un
perso de l'hôte). Chaque réponse nomme aussi son acteur : le perso du joueur dans **cette**
conversation ; une réponse au nom d'un autre perso, ou à la conversation d'un autre joueur, est
refusée et journalisée.

**Ce que produisent les réponses** : appliqué **une seule fois**, chez l'hôte (`_doActions` ne tourne
que là), puis répliqué par les synchronisations existantes :

| Issue | Comment elle arrive chez les joueurs | État |
|---|---|---|
| recrutement | le PNJ entre dans la faction du joueur : l'hôte en fait un perso d'escouade et le donne au joueur **qui lui parlait** (crochet de `PlayerInterface::recruit` : connu au moment même ; sinon par identité, sinon « un seul joueur venait de répondre »). L'éditeur de perso que demandent certaines recrues ne s'ouvre jamais chez l'hôte : chez ce joueur. Les clients savent quel PNJ c'était (`Bind` avec son ancien handle) et leur copie entre dans la faction du joueur | 🟡 tests unitaires |
| commerce | « commerçons » : fenêtre de commerce chez le joueur (déjà là, voir Commerce) | ✅ |
| quêtes, états du monde | `Diplomacy` (états du monde, personnages uniques) | 🟡 |
| relations, primes | `Factions` (relations de la faction du joueur, primes) | ✅ |
| objets et argent donnés ou pris | inventaires et argent de l'hôte | ✅ |
| combat déclenché | IA et combat de l'hôte | ✅ |
| rejoindre l'escouade | voir recrutement | 🟡 |
| quitter l'escouade | **pas géré** : un perso qui quitte la faction du joueur reste « d'escouade » pour le mod jusqu'à ce qu'il sorte du rayon. Pas fait volontairement : l'esclavage et les prisons font aussi sortir des persos de la faction, et ce changement touche au lot escouades | ❌ |

**PNJ qui parlent aux joueurs** (garde qui contrôle, mendiant, esclavagiste, chasseur de primes,
interrogatoire de la Nation Sainte) : la conversation que le jeu de l'hôte lance avec le perso d'un
client s'ouvre chez **ce** client. Les bulles au-dessus des têtes sont montrées à tous.

**La conversation attend la réponse du joueur (0.3.4)** 🟡 (tests unitaires ; expérience `npctalk` à
lancer en jeu).
- Bug du 12/10 : un garde fait sa « vérification de contrebande » à rob1 ; la fenêtre s'ouvre chez lui
  et se ferme 0,15 s plus tard (pareil chez nass4 à 22:24, 1 s). Chez rob, la conversation a même
  continué sans lui (« Non. », comme si une réponse avait été choisie).
- Cause (désassemblage, voir MOTEUR « Clic droit sur un personnage et conversations ») : le jeu
  décompte la minuterie de la réplique dite en bulle et, quand elle tombe à zéro, ferme la
  conversation ou la fait avancer seul. En solo la fenêtre met le jeu en pause : ça n'arrive jamais
  pendant qu'on choisit. Chez l'hôte, la conversation d'un client ne met rien en pause ; celles
  ouvertes par « parler » n'ont pas de bulle et attendaient déjà, celles d'un garde commencent par une
  bulle.
- Maintenant : tant que le joueur a des réponses à choisir, l'hôte garde la minuterie de cette
  conversation (comme la pause du solo), 5 min au plus sans réponse. Une réplique sans réponse avance
  comme dans le jeu. Le monde continue pour tout le monde.
- Si la conversation continue dans le dialogue de l'autre perso, la fenêtre du joueur garde le nom
  du PNJ (avant : fenêtre sans nom, « walks away from the conversation with »).
- Journal de l'hôte : « line kept waiting for the player's answer » ; une conversation que le jeu
  ferme quand même avant toute réponse est décrite (« closed by the game … before any answer », avec
  l'état de son dialogue).

**Une conversation à la fois par PNJ.**
- Ordre « parler » (12 et 126) d'un joueur vers un PNJ déjà en conversation avec quelqu'un d'autre
  (un autre joueur, l'hôte, un PNJ) : refusé avant d'être donné, `Result` « Busy », message
  « *Nom* est occupé : il parle déjà avec *X*. ».
- Au moment où le jeu de l'hôte lancerait la conversation (`startConversation`,
  `startPlayerConversation`), un PNJ pris dans la conversation d'un client ne peut ni en commencer
  une autre ni y être entraîné ; celui qui demandait voit « *Nom* est occupé : il parle déjà avec
  quelqu'un. » (chez lui, ou chez l'hôte). La conversation qui continue (un chef qui prend la suite)
  reste permise.

**Fin propre.**
- **Partir** (bouton de la fenêtre) : l'hôte termine la conversation dans son jeu
  (`Dialogue::endDialogue`), la fenêtre se ferme.
- **Joueur qui se déconnecte** : ses conversations sont terminées chez l'hôte (rien ne reste ouvert
  sur personne), son perso revient à l'hôte comme avant.
- **Combat, téléportation, K.-O., mort** : toutes les 0,5 s, l'hôte termine et ferme une
  conversation dont un personnage est à terre, mort ou disparu, que le jeu a finie sans fermer la
  fenêtre, dont le perso n'est plus à ce joueur, dont un des deux a sauté de plus de 20 m en 0,5 s
  (TP), ou qui se sont éloignés de 100 m de plus qu'au début. Pas de distance absolue : une
  conversation peut commencer de loin (essai du 10/10 : le Chef Voleur aborde le perso du client à
  plus de 40 m, et l'ancienne règle « plus de 40 m » la fermait aussitôt).
- **0.3.4 (correctif, essai `dialogue` du 13/10, 14/16)** : une TP 0,4 s après l'ouverture n'était
  pas vue (les premières positions étaient relevées au balayage suivant, après la TP), et un combat
  ne fermait rien (aucune règle « combat » : la conversation restait ouverte chez le client pendant
  tout le combat). Maintenant une nouvelle conversation est placée dès l'image où l'hôte la voit, et
  un combat d'un des deux persos commencé **après** l'ouverture (vu sur deux balayages de suite) la
  termine ; un combat déjà en cours à l'ouverture ne la ferme pas, jusqu'à ce qu'il finisse
  (`kc::talk::DecideSweep`, `CountFightSweeps`). Journal de l'hôte : « conversation N ends: a fight
  started », « jumped away (teleport: X and Y units since the last sweep) ». La minuterie gardée
  pendant que le joueur choisit (plus haut) n'y était pour rien (`held=0` pendant tout l'essai : la
  réplique du Chef Voleur dure plus de 20 s). À vérifier en jeu.
- **Réplique en double** : le jeu remplit la fenêtre deux fois par réplique (texte, puis réponses) ;
  la même réplique n'est envoyée et numérotée qu'une fois.
- **Vitesse 3** : chaque réplique porte un numéro ; une réponse à une réplique déjà dépassée est
  ignorée (journal « answer to an older line ignored »), le joueur voit la nouvelle.

**Pause : décision pour la coop.** En solo, le jeu se met en pause dès qu'une fenêtre de conversation
s'ouvre (`userPause(true)`, voir MOTEUR). En coop, **pas de pause** : une conversation ne concerne
que son joueur, le monde continue pour les autres.
- La conversation d'un client ne s'ouvre jamais chez l'hôte : pas de pause.
- **Mode construction (0.3.2)** : même règle. En solo il met le jeu en pause ; chez l'hôte avec
  d'autres joueurs, le mod lève cette pause aussitôt (sauf si l'hôte avait déjà mis pause lui-même),
  et les autres continuent de jouer. Celui d'un client ne met en pause que son jeu un instant : il
  reprend l'horloge de l'hôte à l'image suivante. Expérience `buildpause`.
- Celle d'un client n'ouvre pas non plus la fenêtre du jeu chez lui : sa vitesse reste celle de l'hôte.
- La propre conversation de l'hôte, quand d'autres joueurs ont des persos : le mod lève aussitôt la
  pause que le jeu vient de mettre (journal « the host's own conversation: the game is not paused in
  co-op »), à la fin de l'image sur le fil principal (0.3.8 : le faire pendant la création de la fenêtre
  faisait planter le rendu de l'hôte). Seul, l'hôte garde le comportement du jeu.

**Vue de l'hôte** : quand un client parle près de lui, l'hôte voit les bulles (son jeu les dit), pas
la fenêtre du client.

---

## Ordres et objets

### Ordres donnés par un client ✅ / 🟡 selon l'ordre
- **Le joueur** donne ses ordres comme d'habitude : premiers soins, suivre, manger, attaquer,
  porter, ouvrir une porte, dormir, utiliser une machine, parler… L'ordre part à l'hôte, qui le
  fait exécuter par **ce personnage seul**, avec les fonctions d'ordre du jeu. La sélection,
  l'escouade affichée et le panneau de détails de l'hôte reviennent exactement comme avant.
- **Meubles, machines et maisons** : leurs handles diffèrent d'une machine à l'autre. L'hôte
  retrouve donc l'objet « du même type au même endroit ».
- **État par ordre** :
  - ✅ déplacement (expérience `four`), porter et ordres permanents (suite), ramasser (expérience
    `clientpickup`) ;
  - 🟡 arrêt (pas de test dédié) ;
  - 🟡 dormir dans un lit et miner : l'hôte vérifie maintenant que le handle envoyé par le client
    désigne bien un objet du même type au même endroit (sinon il le cherche par type et endroit :
    un handle de meuble peut désigner un autre objet chez l'hôte). Test : expérience `beds`
    (lit libre le plus proche, puis mine), commandes `bedreq` et `minereq` ;
  - 🟡 miner ou utiliser une machine (bug signalé par les amis, corrigé depuis par la recherche
    « type + endroit ») ;
  - 🟡 les autres ordres.
- **Sécurité des acteurs** 🟡 (tests unitaires ; expérience `actorsafety` pas encore lancée en jeu) :
  un client ne fait **jamais** agir un personnage qui n'est pas le sien.
  - Bug signalé en partie réelle : le joueur 2 voulait dormir ou parler à un PNJ, et c'est le perso
    de l'hôte qui y allait. Cause (désassemblage 1.0.68) : `PlayerInterface::unselectAll` ne vide pas
    la sélection, il resélectionne le perso « principal » ; et `objectSelected(perso, false)` refuse
    de retirer le dernier sélectionné. L'hôte, qui sélectionnait « seulement » le perso du client,
    gardait donc son propre perso principal sélectionné : l'ordre partait aux deux (addOrder,
    newPlayerTask, addJob, ramasser) ou au plus proche des deux (lit, conversation). Seule une
    sélection vide chez l'hôte (juste après le chargement, comme dans les tests) était sûre.
  - Maintenant : la sélection est faite **exactement** des acteurs (le principal gardé par le jeu en
    est retiré), vérifiée, sinon l'ordre est refusé sans rien exécuter ; puis la sélection, l'escouade
    affichée, le panneau de détails et le perso principal de l'hôte sont remis, dans le même appel.
  - Chaque demande d'un client nomme son acteur ; l'hôte vérifie, à un seul endroit, qu'il est à **ce**
    joueur (ni l'hôte, ni un autre joueur, ni un PNJ, ni inconnu) avant tout traitement. Refus :
    journal anglais (`refused: actor N not owned by player P`, `auth: [nom] ... refused: ...`),
    compteur par joueur et par règle, réponse `Result` avec un texte en français affiché au joueur.
  - Le client ne demande rien pour un perso qui n'est pas le sien : refusé chez lui avec « Action
    refusée : ce personnage n'est pas le tien. ». Agir **sur** le perso d'un autre (premiers soins,
    suivre, porter un corps) reste possible : l'acteur est le sien.
  - **Cible vérifiée** : chaque numéro de tâche qu'un client peut envoyer est confronté à ce qu'est sa
    cible (construire : un chantier de la faction du joueur ; parler : un PNJ debout ; lit : un lit ;
    machine : une machine ; attaquer : un autre perso ; porter : un corps ; portes, cages...). Numéro
    inconnu, cible introuvable, périmée ou du mauvais type : refusé avant les fonctions d'ordre du jeu.
    Corrige le plantage de l'hôte du test `stress4` (ordre « construire » visant un PNJ, plantage dans
    `Character::addJob`). Changement d'escouade : seulement vers l'escouade d'un joueur.
- **Sélection mixte chez l'hôte** (fix G5) : si la sélection de l'hôte contient le perso d'un autre
  joueur, ce perso en est retiré et l'ordre (déplacement, arrêt, mode passif...) part aux persos de
  l'hôte ; avant, l'ordre entier était refusé. Expérience `passive`.
- **Panneau Tâches** (fix G5) : retirer une tâche (croix) ou la déplacer chez un client est fait par
  l'hôte sur son perso ; l'hôte envoie les listes de tâches avec leurs cibles (`JobState`) et chaque
  client fait la même liste (retire, ajoute, réordonne).
  Expérience `jobs`.
- **Toutes les tâches de l'interface** sont permises sur la bonne cible (liste revue le 11/10 contre
  le désassemblage et la numérotation du jeu, `fcs_enums.def`) : voir docs/MOTEUR.md « Tâches ».
- **Parler, clic sans effet (0.3.4)** 🟡 (expérience `npctalk` à lancer) : le 12/10, Geoffrey (22:11 à
  22:15) puis rob1 (23:00 à 23:10) ne pouvaient pas parler à un marchand jusqu'à une resync ; l'hôte
  n'a reçu **aucun** ordre « parler » d'eux, leurs autres ordres passaient.
  - Cause : le clic droit sur un PNJ ne propose « parler » que si le jeu **du client** trouve une
    réplique « parle-moi » sur **sa copie** du PNJ ; sinon le clic ne fait rien, sans ordre ni message
    (désassemblage, voir MOTEUR). Ce qui différait sur leur copie n'est pas établi (pas de journal des
    clients pour ces minutes : la ligne de journal ci-dessous le dira) ; piste : une copie refaite
    après le déchargement de sa zone (doublure), sans le dialogue ou la boutique de l'original, que la
    resync remplace par le vrai PNJ de la sauvegarde.
  - Maintenant : un clic droit du client sur un personnage qui ne donne aucun ordre est repéré (aucun
    hook d'ordre appelé pendant le clic). Le client écrit pourquoi dans son journal (« right click on
    X gave no order here: … », avec : lié au perso de l'hôte ?, piloté par l'hôte ?, captif ici et chez
    l'hôte ?, réponse du contrôle « parler » du jeu ici, distance). Si c'est un PNJ debout, ni animal,
    ni dans un lit ou une cage ici, et qu'un de ses persos est sélectionné, l'ordre « parler » part quand
    même à l'hôte : **le monde de l'hôte décide** (PNJ debout, « occupé », la conversation du jeu, ou
    « nothing to say »).
  - L'ordre « parler » nomme aussi le PNJ par **son type et l'endroit** où le client le voit : une copie
    non liée au PNJ de l'hôte (perso local, doublure sans alias, handle qui désigne un autre perso chez
    l'hôte) est retrouvée chez l'hôte (le PNJ de ce type le plus proche, à 300 unités au plus ; journal
    « client talk: the NPC (…) found by kind and place »). Pas de changement de protocole : ces champs
    existaient déjà dans l'ordre.
  - Un ordre « parler » que la sélection ne peut pas donner (aucun perso à soi sélectionné : un PNJ ou le
    perso d'un autre joueur sélectionné) est aussi écrit dans le journal du client (« talk order to X
    not sent: … »), en plus du message « Ce personnage appartient à un autre joueur. ».
- **Parler** : jamais « occupé » pour le joueur lui-même (même perso : la conversation revient sur son
  écran ; autre perso à lui : l'ancienne se termine) ; le client lit « X va parler à Y » pendant que
  son perso marche jusqu'au PNJ.
- **Refusés côté client** : recruter au centre d'emploi (55), commerce (118, 119), et les tâches de
  stockage des PNJ (124, 284). Le joueur voit le message « Commercer et ouvrir un coffre ne sont
  pas encore synchronises. » (texte à mettre à jour : les coffres marchent, voir plus bas).

### Objets au sol ✅ (glisser-déposer : 🟡 pas encore vérifié en jeu)
- **Le joueur** voit un objet posé par l'hôte au même endroit chez tout le monde, puis disparaître
  partout quand quelqu'un le ramasse. Un client qui ramasse ou dépose le demande à l'hôte : son
  personnage va chercher l'objet chez l'hôte.
- **Toutes les façons de poser** : glisser un objet d'une fenêtre d'inventaire vers le monde (perso,
  bête de somme, coffre, sac à dos), inventaire plein, l'IA d'un PNJ, et tout ce qu'aucun crochet ne
  voit (sur K.-O. ou mort s'il en tombe quelque chose, sortie d'une machine, etc.).
- **Fonctionnement** :
  - l'hôte annonce l'objet dès qu'il est au sol : crochets sur `Inventory::dropItem` (le chemin du
    glisser-déposer), `CharacterHuman::dropItem` et `CharacterAnimal::dropItem`. L'objet compte
    comme posé dès qu'il est actif hors de tout inventaire, sans attendre son corps physique (que le
    jeu crée parfois quelques images plus tard : l'ancien test l'exigeait et l'objet n'était alors
    jamais annoncé) ;
  - en plus, deux fois par seconde, l'hôte relève les objets à 30 m autour de chaque perso des
    joueurs. Un objet qui apparaît là où un perso regardait déjà est annoncé (posé par un chemin sans
    crochet) ; un objet qui disparaît de là est annoncé ramassé ; une pile qui change de nombre (ou un
    objet annoncé qui a roulé à plus de 3 m, **une fois arrêté** : 0.3.4, un membre tranché qui
    roulait sur une pente était retiré et recréé chez les clients toutes les 0,5 s) est annoncée de
    nouveau. Un objet qui entre dans le champ
    parce qu'on marche, qu'on est téléporté ou qu'une zone charge est seulement noté : les clients
    l'ont par la sauvegarde ;
  - chaque objet n'est annoncé qu'une fois (les crochets s'emboîtent) ; chez le client, une annonce
    répétée est ignorée, et un objet identique (même pile) déjà posé à moins de 0,3 m et qui ne
    représente aucun autre objet de l'hôte (sa copie de la sauvegarde) est adopté au lieu d'être créé
    en double. Si la zone du client charge après coup sa propre copie au même endroit, la copie créée
    est retirée (toutes les 2 s) ;
  - un client qui lâche un objet (son perso, sa bête, le sac à dos qu'un de ses persos porte, un
    coffre qu'il a ouvert, un corps) le demande à l'hôte ; pour un coffre ou un corps, c'est son
    perso le plus proche qui le pose. L'hôte refuse depuis le perso d'un autre joueur ;
  - **rien ne bouge chez le client pour un dépôt qui ne peut pas partir** : la session publie à
    chaque instant les inventaires depuis lesquels un dépôt peut être demandé (`SetDropSources`) ;
    la fenêtre d'inventaire refuse aussitôt les autres (l'objet reste ou revient à sa place, toast
    « Objet non posé : … Rien n'a bougé. »). Le jeu du client ne pose jamais rien lui-même au sol, ni
    ne ramasse un objet du monde. Un dépôt refusé plus tard (cas rare) fait revenir tout de suite
    l'état de l'hôte, avec une note dans le chat ;
  - un perso est nommé à l'hôte par le handle de l'hôte : une doublure (perso créé par l'hôte, perso
    d'un joueur revenu après un plantage) ou un perso qui a changé d'escouade a un autre handle chez
    le client. Le dépôt envoyait le handle local : « the host does not know that inventory » et
    l'objet disparaissait (partie du 10/10, corrigé) ;
- Vérifié par les expériences `ground` (objets posés puis ramassés par l'hôte) et `clientpickup`
  (ramassage demandé par un client) ; `grounddrop` (chemin du glisser-déposer : minerai, arme,
  armure, par l'hôte, par le client, les deux à la fois, K.-O. et mort) écrite, pas encore lancée.
  Test unitaire `TestGroundDrops`.
- 🟡 Limites : les objets à plus de 30 m de tout joueur ne sont vus que par les crochets. Le
  refus local (remettre l'objet tenu à la souris à sa place) n'est pas encore vérifié en jeu.
- Ramassage par un client : l'hôte journalise où l'objet est arrivé (« in the inventory of the
  character that was sent », ou un autre perso). Il n'annonce plus comme « ramassé » un objet que
  son jeu vient de créer et donne à un inventaire (stock d'un marchand, équipement d'un PNJ qui
  apparaît) : seul un objet actif dans le monde ou rangé dans un groupe d'objets compte
  (`kenshi::ItemPlacedInWorld`). Chez le client, la reconstruction d'un inventaire ne laisse plus le
  jeu détruire un objet qu'elle ne peut pas poser à la place de l'hôte : il va dans le sac.
- 🟡 Un objet qui traînait déjà dans la sauvegarde a un autre handle chez chaque joueur : l'hôte le
  retrouve par type et endroit, le plus proche à moins de 40 unités, parmi **tous** les objets hors
  inventaire (marchandises de magasin, objets de décor de la ville, que le jeu range dans un groupe
  d'objets ou garde non physiques). Puis il donne au perso du client l'ordre « ramasser » du jeu
  lui-même : le perso y va et le prend, en le volant (avec la réaction des gardes) s'il appartient à
  quelqu'un. Pendant une pause (dont celle de l'éditeur de personnage d'un joueur qui arrive), la
  demande attend la reprise. Expérience `groundpick` (à lancer en ville).

### Inventaires, équipement, fouille des corps ✅
- **Le joueur** voit le même inventaire et le même équipement partout. Il peut fouiller un
  personnage K.-O. ou mort par clic droit : son personnage s'y rend via l'hôte, puis la fenêtre de
  fouille du jeu s'ouvre chez lui.
- **Fonctionnement** : chaque objet déplacé dans une fenêtre d'inventaire du client devient une
  demande de déplacement (`InvOp`) que l'hôte rejoue. L'hôte refuse de vider un PNJ conscient ou
  le personnage d'un autre joueur, et renvoie alors l'état réel. On peut aussi poser des objets sur
  un corps K.-O. ou mort, comme dans le jeu.
  - Un objet lâché sur une case occupée (des bottes sur un perso qui en porte déjà) : le jeu échange
    les deux objets ; l'hôte reconnaît la paire de déplacements et fait le même échange d'un coup.
  - Un déplacement qui libère une case passe avant celui qui la remplit (ranger son arme dans le sac
    puis prendre celle du corps).
  - Une pile lâchée sur une pile du même objet s'y ajoute chez l'hôte aussi (au lieu d'être posée
    ailleurs, ce qui faisait « sauter » l'inventaire du client), jusqu'au maximum d'une case selon le
    jeu (`Item::isStackable`, bonus du sac compris), une unité sur une unité comprise (v0.3.2, 3c :
    avant, le sac se remplissait chez l'hôte seul). Ce qui ne s'empile pas échange sa place.
  - **Inventaire propriétaire** (v0.3.2, à tester en jeu) : l'hôte retire, détruit, lâche ou ajoute
    toujours un objet par l'inventaire qui le possède (celui de sa section : le sac porté a le sien), et
    ne détruit rien qui soit encore listé. Un contrôle toutes les 3 s répare un sac abîmé (voir
    `INVCHECK sweep` dans JOURNAUX.md). Expérience `backpack`, commande `invcheck`.
  - Expérience `lootswap`, tests `TestInventorySwaps`.
  - Chez le client, l'inventaire d'une copie est refait à l'identique de celui de l'hôte, même
    dans une section d'équipement que son jeu tient désactivée (bottes, chemise d'une doublure de
    PNJ, qui finissaient dans le sac : stress à 4 joueurs du 10/10). Un objet qui reste ailleurs
    est nommé au journal (`inventory of … not as on the host`). Non revérifié en jeu.
- **Toutes les créatures** (0.3.1, pas encore vérifié en jeu) : humanoïdes et animaux, d'une chèvre
  à un léviathan, se fouillent pareil. Le dépeçage n'est pas une action à part dans Kenshi : la
  viande, les peaux, les dents, les perles de léviathan sont dans l'inventaire de l'animal mort et se
  prennent dans la fenêtre de fouille. La fenêtre s'ouvre quand le pilleur est au bord du corps,
  selon sa taille (`kc::loot` : rayon et coque de sa race, fois son échelle) ; un pilleur arrêté
  contre un grand corps l'ouvre aussi. Un animal recréé chez un client a l'âge de celui de l'hôte,
  donc sa taille. Tests `TestLootCreatures`, `TestBigBodyDrop`, expérience `lootcreature`.
- **Coffres et machines fermés** (0.3.4, à vérifier en jeu) : chez le client, un coffre ou une
  machine ne compte comme touché par le joueur que pendant que sa fenêtre est ouverte. L'inventaire
  d'une machine est synchronisé chez tous, ouvert ou non : ce qui y change chez le client fenêtre
  fermée (sa production, un autre rangement) ne part jamais à l'hôte, il revient à l'état de l'hôte.
  Une machine que l'hôte ne suit plus est oubliée par les clients (`Unbind`). L'hôte écrit au journal
  ce qu'il a fait de chaque demande : fait, refusé (et pourquoi), ou sans effet. Avant : trois clients
  demandaient toutes les 3 s pendant 90 min de « déplacer » la viande d'un feu de camp (12/10). Test
  `TestMachineInventoryClosed`, expérience `machineout`.
- **Limite** : un objet tenu à la souris pendant un glisser-déposer laisse 10 s avant le retour à
  l'état de l'hôte.

### Contenants (coffres, étagères, coffres-forts) et vol ✅ — vol repéré 🟡
- **Le joueur** fait clic droit sur un contenant. Son personnage le plus proche y va via l'hôte,
  puis la fenêtre de fouille du jeu s'ouvre chez lui sur une copie du contenu de l'hôte. Il peut
  prendre, déposer ou voler.
- **Fonctionnement** :
  - l'hôte retrouve le contenant par type et endroit ;
  - il lui attribue un identifiant réseau et n'envoie son contenu qu'aux joueurs qui l'ont ouvert ;
  - prendre dans un contenant qui n'est pas à nous est un vol, décidé par le jeu de l'hôte avec ses
    propres règles : le crime est enregistré et les propriétaires peuvent s'en apercevoir ;
  - si le joueur est vu, la fenêtre se ferme (« Pris en train de voler ! ») et l'objet reste ;
  - la fenêtre se ferme aussi si le personnage s'éloigne (« trop loin »).
- **Vérifié en ville** (`kctest_town`) : un « Grand Panier » des Shinobi, objet volé sans être
  vu, contenant vide des deux côtés. Le cas « pris en flagrant délit » n'a pas encore été vérifié
  en jeu.
- **Limite** : chez le jeu, prendre dans un bâtiment de catégorie « CAMPING » n'est pas un vol.
  Le test de vol du mod ne reprend pas explicitement cette exception. Il ne compte pas de vol quand
  le contenant n'a pas de propriétaire : ce cas est peut-être couvert, à vérifier.

---

## Monde

### Heure, vitesse, pause ✅
- **Le joueur** a l'heure, la vitesse et la pause de l'hôte. Chez un client, espace et F2/F3/F4
  n'ont pas d'effet durable.
- Quand l'hôte met en pause, chaque client tourne encore 0,3 s au ralenti pour poser tout le monde
  exactement où l'hôte s'est arrêté, puis se met en pause : le jeu n'enregistre aucune position
  pendant la pause.
- Vérifié par la suite (« pause en pleine course », 0,000 à 0,024 d'écart).
- L'heure du client est recalée sur celle de l'hôte (`ClockSync`) : écart de plus de 0,002 h, il
  tourne 3 à 10 % plus vite ou plus lentement jusqu'à la rattraper ; plus de 0,008 h (un client
  figé par une zone qui charge), ou plus de 0,002 h pendant une pause de l'hôte, l'heure est
  recalée d'un coup. Le stress à 4 joueurs du 10/10 finissait à 0,16 h d'écart avec l'ancien
  rattrapage seul ; le recalage n'est pas encore vérifié en jeu.

### Météo et effets météo ✅
- **Le joueur** a la même météo par région, ainsi que les mêmes éclairs, rayons, tempêtes et
  nuages de gaz, au même endroit. Ce qu'un effet inflige est décidé par l'hôte.
- Vérifié en jeu : 65 régions sur 65 identiques, y compris après un changement forcé.

---

## Outils de l'hôte

### Resynchroniser ✅
- **L'hôte** dispose de boutons « Resync » (par joueur) et « Resynchroniser tout le monde » dans
  la fenêtre Multijoueur, ou de la commande `resync [id]`. Le joueur quitte la session puis la
  rejoint aussitôt : il recharge le monde de l'hôte tel qu'il est maintenant et retrouve son
  personnage.
- Vérifié par la suite.
- **Perso occupé pendant une resync (0.3.5, branche night-posture, à vérifier en jeu :
  `trainresync`)** : le perso d'un joueur parti est arrêté comme par le bouton « stop » du jeu (ordres
  effacés, tâche en cours terminée), retiré du mannequin, de la machine ou de la chaise, sorti d'un lit
  s'il est éveillé : la sauvegarde qu'il recharge n'a plus son entraînement, et plus de barre
  d'entraînement restée au-dessus de son perso.

### Administration de l'hôte (dieu, TP, XP, soins, argent, objets) 🟡 implémenté, à vérifier en jeu
- **L'hôte** a, dans la fenêtre Multijoueur, une liste des joueurs (nom, ping, personnages, persos
  à terre) avec une ligne d'actions par joueur et une ligne « Tout le monde » (l'hôte compris) :
  - **Dieu** : case à cocher, l'état est affiché. Le mode dieu est retenu par joueur (compte Steam,
    sinon nom), pas par personnage : il est réappliqué 5 fois par seconde aux persos de ce joueur,
    donc il tient aux changements de zone, aux reconnexions et aux nouveaux persos. « Tout le
    monde » couvre toute l'escouade, nouveaux venus compris ; décocher un joueur pendant ce temps
    laisse les autres en mode dieu. Il s'arrête quand l'hôte cesse d'héberger. Activer le mode dieu
    soigne d'abord ; ensuite le sang ne descend plus sous son maximum depuis l'activation (un combat
    le faisait encore baisser un peu malgré les coups refusés).
  - **TP** : ses persos près de l'hôte (« TP moi »), l'hôte près de lui (« Aller »), près d'un autre
    joueur ou au *point marqué* (« TP à… »). Le point marqué est le dernier endroit où l'hôte a
    ordonné un déplacement par clic droit au sol (`PlayerInterface::playerMove`, déjà détourné) :
    on a ainsi la hauteur du sol. Les commandes acceptent aussi des coordonnées. C'est le TP admin
    sûr (`TeleportCharacters`) : un corps à terre est relevé avant, téléporté à une image suivante
    (un ragdoll actif ne se déplace pas, même coupé dans la même image), recouché à l'arrivée et
    revérifié une fois couché (reparti à son ancienne place : renvoyé et laissé debout), un perso
    porté est posé ; le jeu du joueur téléporté a droit à 120 s de gel (chargement de zone).
    Confirmation (second clic) quand un des persos déplacés est à terre.
  - **XP** : une compétence (ou toutes) et une quantité réglées sous la liste, en points
    d'expérience ou en niveaux. Les points passent par la fonction du jeu `increaseStat`, par
    appels de 20 au plus (le jeu refuse au-delà) : mêmes rendements décroissants qu'en jouant. Les
    niveaux aussi, chaque appel calculé pour tomber juste ; tout près de 100 (où les gains
    deviennent infimes), le reste est écrit directement après 600 appels. Les valeurs de l'hôte
    partent chez les clients par la synchro habituelle des compétences. Confirmation au-delà de
    1000 points ou 10 niveaux ; refus au-delà de 20000 points ou 100 niveaux.
  - **Soigner** : `Character::healCompletely` (blessures, sang, K.-O.), puis relève un perso resté
    inconscient.
  - **Argent** : cats ajoutés (ou retirés) à l'argent commun de l'escouade.
  - **Multiplicateurs « Soin » et « Expérience »** (0.3.2, 🟡 à vérifier en jeu) : deux curseurs de
    x1 à x10 (défaut x1), envoyés au relâchement, enregistrés dans `KenshiCoop.ini` (`[host]
    heal_rate`, `xp_rate`) et repris à la partie suivante. Commandes : `admin rate heal <x>`,
    `admin rate xp <x>`, `admin rates` (valeurs et constantes du jeu). L'hôte multiplie les
    **constantes globales du jeu** (`GlobalConstants`, lues des données du jeu au chargement) :
    « heal rate mult » et « resting heal rate mult » (guérison des membres, au repos dans un lit /
    sac de couchage ou non), « exp gain multiplier » (tous les gains d'XP en jouant). Pas de
    détour ni de nouveau message : la santé et les compétences arrivent chez les clients par la
    synchro habituelle. Effet sur **tous les personnages du monde de l'hôte** : ceux de l'hôte, ceux
    des clients (tous dans l'escouade de l'hôte) **et aussi les PNJ** (la constante est globale).
    Seulement pendant que la partie est hébergée : en solo ou en quittant, les valeurs du jeu sont
    remises ; si le jeu relit ses constantes (chargement), sa nouvelle valeur devient la base.
    Les gains « admin xp » passent par `increaseStat` directement : non multipliés. Limite connue :
    le jeu refuse un gain de plus de 20 points en un appel ; à x10, un gros gain rare pourrait être
    refusé (à surveiller).
  - **Faire apparaître des objets** (repli sous la liste) : n'importe quel objet du jeu, posé au
    sol près du perso sélectionné de l'hôte (« près de moi ») ou près du premier perso debout d'un
    joueur choisi dans la liste.
    - *La liste* : tous les modèles d'objets que la fabrique du jeu sait faire, lus dans les
      données du jeu une fois par monde chargé (`kenshi::SpawnCatalog`) : armes, arbalètes,
      armures, objets, sacs à dos, cartes, membres robotiques (`itemType` 2, 107, 3, 4, 46, 102,
      111 ; les mêmes numéros que dans les fichiers de données). Les armes qu'aucun fabricant ne
      fait (les « armes » des animaux) sont écartées. Chaque objet a une catégorie
      (`kc::admin::Classify`) : pour les objets, le champ « item function » des données (7 :
      matériaux de construction, 3 et 15 : nourriture, 1, 2 et 12 : soins, 13 : livres, 11 : plans,
      0 : matériaux d'artisanat, 8 : drogue et alcool, 9 : outils, 16 : munitions, 17 : membres,
      14 : argent) et le drapeau « artifact » (artefacts : livres de science anciens, cœurs d'IA,
      recherche d'ingénierie…).
    - *La fenêtre* : une ligne de favoris (Matériaux de construction `580-gamedata.base`, Tissu,
      Fer (plaques), Cuivre, Nourriture (pain), Bandages (trousse basique)), une recherche (tous
      les mots dans le nom anglais, ou le sid exact), un filtre par catégorie, la liste (nom,
      catégorie, taille de pile la plus grande), la quantité, la cible et « Faire apparaître ».
      Pour une arme ou une arbalète : le fabricant et le modèle (le matériau que prend
      `createItem` ; les références « weapon models » du fabricant, la meilleure d'abord).
    - *La création* : la fabrique du jeu (`CreateItemFromState`, la même que pour les copies des
      clients), puis l'objet est posé dans le monde comme un objet lâché (`CreateGroundItem` :
      `setInventoryWeAreIn` vide, `Item::activate` à l'endroit voulu). Piles de la taille que
      permet le champ « stackable » des données (1 pour la plupart des objets, dont les
      matériaux de construction : 20 matériaux = 20 objets au sol), réparties en spirale carrée
      autour du perso (5 unités entre deux piles, 7 pour les armes ; 500 objets tiennent dans
      12 m), au niveau du terrain en plein air, à la hauteur du perso à l'intérieur.
    - *Les clients* : chaque pile est annoncée tout de suite comme un objet lâché
      (`KenshiWorld::NoteItemDropped`, le chemin des crochets de lâcher) ; le balayage du sol de
      l'hôte la verrait aussi, mais seulement autour d'un perso immobile depuis 2 s : l'annonce
      directe ne dépend pas de ça. Le client en fait sa copie (`ApplyGround`), et un ramassage
      (par l'hôte ou par un client) passe par le chemin habituel.
    - *Limites* : 500 objets par clic (commande refusée au-delà), confirmation (second clic)
      au-delà de 100. Journal en anglais (« admin: spawned 12 x Building Material
      (580-gamedata.base) in 12 stack(s) of up to 1 near player 2 (…) at (…), 12 announced to the
      clients ») ; message à l'écran pour l'hôte ; message en français au joueur ciblé
      (« L'hôte a fait apparaître 12 × Building Material au sol près de toi. »).
- Chaque action s'exécute sur le fil du jeu de l'hôte, est journalisée en anglais (« admin: … ») et
  le joueur concerné reçoit un message en français dans son fil de discussion (« * L'hôte t'a
  téléporté près de lui. ») ; l'hôte, lui, voit un message à l'écran.
- Les mêmes actions en commandes (console dans le jeu, console hors du jeu) : `admin god`,
  `admin tp`, `admin xp`, `admin heal`, `admin money`,
  `admin spawn <sid|nom> <n> [here|<id>] [fabricant] [modèle]`, `admin list` (voir le README). Les anciennes
  `god`, `heal` et `xp <id> <n>` (niveaux dans toutes les compétences) passent par là.
- **Le client** n'a ni la section ni les commandes : sa console répond « commande réservée à
  l'hôte », et aucun message réseau ne permet d'en demander une (pas de changement de protocole :
  le message au joueur est un `Chat` « de l'hôte », comme pour un commerce refusé).
- Tests : `TestAdmin` (syntaxe, calcul de l'XP du jeu, registre du mode dieu, message à un seul
  joueur ; `admin spawn`, piles, répartition au sol, recherche, catégories) ; expérience `admin`
  (pas encore lancée en jeu ; elle fait apparaître 12 matériaux de construction près du perso du
  client, les compte des deux côtés et les fait ramasser par le client).
- **Pas fait** : remettre la faim à zéro (l'échelle de la faim n'est pas connue avec certitude) ;
  ressusciter un mort ; la qualité d'une armure apparue (le niveau passé à `createItem` vaut 0 :
  son sens pour une armure n'est pas vérifié) ; noms des objets en français (ceux du jeu, en
  anglais).
- **À vérifier en jeu (objets)** : qu'un objet créé ainsi chez l'hôte se ramasse, se sauvegarde
  et reste par terre comme un objet lâché ; la hauteur de pose (1 unité au-dessus du sol) ; une
  arbalète sans fabricant ; les numéros de catégories lus dans les fichiers de données de Kenshi
  1.0.68 (`gamedata.base`, `rebirth.mod`, `Newwworld.mod`, `Dialogue.mod`), pas dans le jeu.

### Téléportation admin (« TP vers moi ») ✅ — perso à terre ou porté 🟡 implémenté, à vérifier en jeu
- Un personnage à terre (K.-O.) est désormais déplacé aussi : il quitte le ragdoll, est téléporté,
  puis se recouche 0,5 s plus tard s'il est toujours inconscient (un ragdoll lancé juste après une
  téléportation serait projeté). Un personnage porté par quelqu'un est d'abord posé.
- Test : expérience `tpdown`.
- **Le corps reste où on l'a envoyé (0.3.4, à vérifier en jeu)** : un ragdoll démarre là où est le
  nœud de scène du corps, qu'une téléportation ne bouge pas ; le corps reprenait donc sa place
  d'avant en se recouchant (`tpdown` du 13/10 : 193,5 unités). Le nœud est maintenant placé avec le
  corps à chaque téléportation et avant qu'il se recouche (aussi chez le client avant chaque chute
  d'une copie). Journal : « tp: … its body's scene node N units from there: moved with it ».
- **Fin de la marche et des ordres (0.3.4, à vérifier en jeu)** : chaque perso téléporté reçoit le
  « stop » du jeu (arrêt de la marche, file d'ordres vidée : `kenshi::StopCharacter`), sans toucher à
  ses travaux permanents, puis est arrêté une seconde fois s'il marche encore au contrôle qui suit.
  Avant, il repartait en courant vers sa destination d'avant (« TP moi » de nass4, 12/10 23:11:30 ;
  échecs « TP admin : le perso du joueur arrive près de l'hôte » de `suite` et `tpdown`, 193 à 597
  unités). Journal : « tp: … moved (walk and orders ended) ». Expérience `tpstop`.
- **L'hôte** dispose d'un bouton « TP vers moi » par joueur, ou de la commande
  `tp <id> [vers <id>]`. Les personnages du joueur arrivent à côté du personnage sélectionné de
  l'hôte (ou de ceux d'un autre joueur) : pratique pour débloquer quelqu'un.
- Vérifié par la suite (31/32 à 19 h 05).
- **Limite** : ne déplace pas un personnage à terre. Le moteur ne téléporte pas un ragdoll actif,
  ce qui explique l'échec de 19 h 34.

### Quitter la session 🟡 (vérifié en test, pas encore entre amis)
- **Le joueur** qui quitte, ou qui perd l'hôte, garde une copie du monde **en pause**. La fenêtre
  Multijoueur explique qu'il ne joue plus dans la partie de l'hôte et propose « Quitter le jeu ».
  Kenshi ne sait pas revenir à son écran titre ; pour reprendre une de ses parties : Échap, puis
  Charger.

### Journaux et console de l'hôte ✅ (accents 🔧)
- **L'hôte** dispose d'une fenêtre Windows **hors du jeu** (Ctrl+Shift+W, ouverte automatiquement
  quand il héberge) :
  - la liste des joueurs (ping, personnages, état, qualité de la synchro) ;
  - le journal en direct, avec **les lignes de chaque client** ;
  - une ligne de commande.
- Les journaux sont en anglais et ceux des sessions précédentes sont archivés. Détails dans
  [JOURNAUX.md](JOURNAUX.md).
- **En cours** : les accents de cette fenêtre s'affichaient mal (« Ã‰tat ») ; correction par la
  compilation des sources en UTF-8.

### Rapport de bug en une commande (`/bug`) 🟡 (v0.3.5, tests unitaires ; expérience `bugreport` à lancer en jeu)
- **Tout joueur** (hôte ou client) tape `/bug` suivi d'une courte phrase dans la console du jeu
  (**Ctrl+Shift+K**), ou dans la console hors du jeu de l'hôte. `/bug` seul marche aussi ; `bug
  <phrase>` est accepté. Il n'y a pas de zone de saisie de chat à part : la console sert de chat.
- **L'hôte** écrit un fichier dans `KenshiCoop_bugs\` (dossier de Kenshi, à côté de
  `KenshiCoop.log`), nommé `bug-AAAA-MM-JJ_HH-MM-SS-<nom>.txt`. Il contient :
  - l'en-tête : heure, version du mod, protocole, joueur qui signale, sa phrase, vitesse et pause,
    horloge du jeu, dernière sauvegarde chargée ou faite (si connue), empreinte du monde ;
  - les joueurs : numéro, nom, ping, s'il est en jeu ou en train d'arriver, son dernier rapport
    de synchro (et son âge), ses personnages avec leur position ;
  - les **10 dernières minutes du journal de l'hôte**, qui contient déjà les lignes de chaque client
    (`[nom] ...`).
- **Tout le monde** voit dans le chat « Rapport de bug de rob1 enregistré
  (bug-2026-10-13_22-15-04-rob1.txt). ». La ligne `/bug ...` elle-même n'est pas montrée comme du
  chat.
- **Ordre des lignes** : avant d'envoyer la demande, le client écrit `bug report requested: <phrase>`
  et envoie toutes ses lignes de journal en attente. Elles passent par le même canal fiable que la
  demande et arrivent donc avant elle. L'hôte attend encore 1,5 s avant d'écrire le fichier.
- **Limite** : un rapport par joueur toutes les 30 s ; au-delà, le joueur lit « Rapport déjà envoyé
  il y a moins de 30 s. ».
- **Mémoire** : le journal récent est gardé en mémoire au fil de l'eau (10 minutes, 20 000 lignes et
  4 Mo au plus) ; le rapport ne relit jamais le fichier.
- **Sans changement de protocole** (36) : la demande est un message de chat ordinaire. Un hôte
  0.3.4 l'affiche simplement comme du chat.
- **Test** : `/bug` du client dans l'expérience `bugreport` (voir [TESTS.md](TESTS.md)).

---

## En cours et à faire

### Commerce ✅ (vérifié en jeu le 9 octobre)
- **Le joueur** parle à un marchand et choisit « commercer » comme d'habitude. La fenêtre de
  commerce du jeu s'ouvre **chez lui**, jamais chez l'hôte. Elle montre le stock du marchand tel
  que l'hôte l'a. Il achète et vend par glisser-déposer ou clic droit, aux prix du jeu.
- **Cohérence** : un objet acheté par un joueur disparaît du stock partout. Une fenêtre déjà
  ouverte sur ce marchand, chez un autre joueur ou chez l'hôte, se rafraîchit d'elle-même : elle
  ne propose plus cet objet. L'argent du joueur et celui du marchand sont ceux de l'hôte.
- **Fonctionnement** :
  - l'hôte intercepte la fenêtre que son jeu ouvrirait pour le personnage d'un autre joueur, quel
    que soit le côté où ce perso arrive (dialogue lancé par le joueur ou par le marchand, clic
    droit) et même pendant l'exécution de l'ordre du client (fix G5, expérience `tradepaths`) ;
  - il envoie à ce joueur le marchand et les meubles d'où il vend (ses comptoirs, les meubles de
    son bâtiment), traités comme des contenants ouverts ;
  - le client ouvre la vraie fenêtre de commerce du jeu ;
  - chaque achat ou vente part à l'hôte avec le prix que le jeu du client a compté (il dépend de
    l'état de l'interface, que l'hôte n'a pas) ;
  - l'hôte vérifie que l'acheteur peut payer, déplace l'objet et l'argent, puis renvoie le stock ;
  - un achat refusé (pas assez d'argent, objet déjà parti) revient en arrière, objet et argent.
- **Vérifié en jeu** (expérience `trade`, marchand Shinobi en ville, 12 points sur 13 puis la
  vente à la main) :
  - la fenêtre s'ouvre chez le client et pas chez l'hôte, avec les 15 objets du stock ;
  - un achat de 745 cats est payé chez l'hôte, avec le même argent partout ;
  - une vente rapporte l'argent au client chez tout le monde ;
  - les inventaires sont identiques ;
  - la fenêtre de l'hôte sur ce marchand ne propose plus l'objet acheté par le client.
- **Sécurité** : la fenêtre du jeu montre les objets des comptoirs eux-mêmes. Quand le stock change
  sous une fenêtre ouverte, elle se ferme un instant, les comptoirs prennent le stock de l'hôte,
  puis elle se rouvre. Un personnage montré par une fenêtre n'est jamais supprimé sous elle. Ces
  deux cas faisaient planter le client.
- **Marchand remplacé chez le client** (0.3.1) : quand le client a une doublure du marchand
  (sa ville générée à part chez lui, avec d'autres identifiants), cette doublure n'avait pas de
  bâtiment domicile et la fenêtre restait vide (puis clignotait, rouverte 3 fois). Le client lui
  donne maintenant le bâtiment des comptoirs envoyés par l'hôte avant d'ouvrir la fenêtre ; plus
  de réouverture.
- **Doublure remplacée par le vrai marchand pendant le commerce** (0.3.4, à vérifier en jeu,
  expérience `tradeswap`) : la fenêtre reste ouverte et continue avec le vrai PNJ de l'hôte (en 0.3.2
  et 0.3.3 elle se fermait, environ 1 s après l'ouverture, pour ne pas planter). L'argent du marchand
  est celui de l'hôte, revérifié après l'ouverture et à ce changement. Un marchand ambulant (qui vend
  depuis les sacs de son escouade) ferme encore la fenêtre dans ce cas.
- **Limites** :
  - la détection des objets volés à la revente n'est tirée que par le jeu du client.

### Nourriture partagée entre joueurs ✅ (0.3.15, testé en jeu le 7/12)
- Le jeu a une option « Partager la nourriture » : un perso affamé mange dans le sac à dos des membres de
  **son escouade** à 20 m au plus. Chaque joueur a ses propres escouades : la nourriture du sac d'un ami
  n'était jamais mangée (signalé le 23/11).
- Chez l'hôte, cette recherche voit maintenant aussi les persos des escouades des autres joueurs : un perso
  affamé mange dans le sac à dos porté par n'importe quel perso joueur à 20 m, son escouade d'abord. Mêmes
  règles que le jeu : option cochée chez l'hôte, sacs à dos seulement (pas l'inventaire du perso), même
  portée. Ce qui est mangé disparaît du sac partout (synchronisation habituelle des sacs).
- Test : `coop_test.py foodshare` (le perso du client, seul dans son escouade et affamé, à côté d'un perso de
  l'hôte qui porte du pain dans son sac). Le 7/12 : le pain quitte le sac (5 → 4) chez l'hôte et chez le client,
  journal de l'hôte « food: Coucoudz 2 is hungry: looks in the backpacks of its squad (1) and of the other
  player squads (5) ».
- Détails : MOTEUR.md, « Nourriture partagée dans l'escouade ».

### Marchands ambulants et sacs à dos 🟡 (implémenté, protocole 33, à vérifier en jeu)
- **Le joueur** commerce avec une caravane ou un nomade (un marchand sans bâtiment) comme avec un
  marchand de ville : la fenêtre du jeu s'ouvre chez lui avec le vrai stock, même pendant que la
  caravane marche. Achats et ventes sont payés chez l'hôte ; stock et argent sont les mêmes partout.
- **D'où vient le stock** : le jeu construit la fenêtre d'un marchand sans bâtiment à partir des sacs
  à dos portés par les membres de son escouade (bêtes de somme, gardes, lui-même) : le premier
  objet de la section de type 12 de chaque inventaire, et la première section de l'inventaire de ce
  sac (constructeur de `ShopTrader`, voir MOTEUR.md).
- **Sacs à dos portés** : le contenu du sac porté par chaque personnage suivi (joueurs compris) est
  synchronisé comme un inventaire, sous un identifiant à lui (message `BagBind`). Chez le client il
  est rattaché au même sac (même modèle) porté par sa copie du personnage ; un sac changé est
  rattaché à nouveau et rempli comme chez l'hôte. Un joueur range et sort ses objets de son propre
  sac : l'hôte rejoue le déplacement.
- **La fenêtre se ferme** (avec un message) quand le marchand ou une bête qui porte le stock est à
  terre, meurt, se bat, s'éloigne à plus de 150 m du joueur, ou n'est plus suivi.
- **Vol** : un clic droit sur la bête de somme d'un PNJ ouvre chez le client la fenêtre de pillage
  du jeu. Ce qu'il y prend passe par l'hôte comme un vol : le jeu de l'hôte enregistre le crime, tire
  s'il est vu (fenêtre fermée, « Pris en train de voler ! ») et la prime est celle de l'hôte partout.
- **Bête morte** : elle garde son sac, identique partout ; on la pille comme un corps (ce que le
  client prend vient de l'hôte, rien n'est créé ni perdu).
- **Sécurité** : jamais de comptoir de remplacement (l'ancien plantage dans `ShopTraderInventory`).
  Le sac est un objet du jeu (`ContainerItem`) : son inventaire est lu par
  `RootObject::getInventory` (vt 0x160), qui renvoie null pour un objet ordinaire.
- **Limites** : quand plusieurs joueurs commercent en même temps avec la même caravane, chaque
  achat rafraîchit les fenêtres ouvertes (comme en ville). Aucun modèle de caravane n'est créé par
  le harnais : l'expérience `caravan` a besoin d'une sauvegarde avec une caravane près de
  l'escouade.

### Esclaves, barres de progression, déguisement (0.3.5, lot 5) 🟡 (à vérifier en jeu)
- **Marchands d'esclaves** : « Je voudrais acheter / vendre des esclaves » dans la conversation d'un
  client ouvre la fenêtre des esclaves chez lui (cachée chez l'hôte), avec les prix de l'hôte ; l'hôte
  fait l'affaire (argent de la faction). Un esclave acheté est libéré, suit l'acheteur et lui parle,
  comme en solo. On ne vend que ses propres persos, jamais son perso principal.
- **Barre de progression** des actions minutées (crocheter, scier, forcer une serrure, menottes...) du
  perso d'un client : faite par le jeu de l'hôte, dessinée aussi chez ce client (barre du jeu, sinon
  une ligne de l'overlay).
- **Déguisement** : calculé par le jeu de l'hôte, refait aussitôt quand un client change de tenue,
  recopié sur la copie du client (indicateur « In Disguise » du jeu, ligne « Déguisé en ... » de
  l'overlay) ; chaque changement est écrit dans le journal de l'hôte.
- **Inventaires redemandés** : un client qui n'arrive plus à reconstruire l'inventaire de ses persos
  (après un TP lointain) le redemande à l'hôte ; une fenêtre de commerce attend qu'il soit à jour.
- **Tâche retirée** (croix du panneau Tâches) : l'action en cours de cette tâche (un « suivre »)
  s'arrête aussi, chez l'hôte, pour tous les persos de la faction.

### Animaux de l'escouade 🟡 (à vérifier en jeu)
- Bêtes de somme, chiens, chèvres... achetés ou apprivoisés sont des membres de l'escouade comme les
  autres : position, santé, faim (dans les signes vitaux) et inventaire sont ceux de l'hôte partout ;
  les ordres d'un client sur ses animaux passent par l'hôte.
- **À qui** : à l'hôte, sauf :
  - un personnage qui rejoint l'escouade juste après qu'un seul joueur a répondu dans une
    conversation (un animal acheté à un marchand d'animaux, une recrue) est à ce joueur ;
  - l'hôte peut en donner un à un joueur.
- **Suivre son maître** : un animal donné à un joueur passe dans l'escouade du personnage de ce
  joueur, chez l'hôte : il le suit comme le jeu fait suivre une escouade.
- Un joueur qui part rend ses personnages à l'hôte (ils s'arrêtent) ; **quand il revient (même
  compte Steam, ou même nom sans Steam), l'hôte lui rend ceux qu'il avait** (animaux et recrues
  compris), s'ils sont encore à l'hôte.
- **Limites** : si plusieurs joueurs parlaient en même temps, le nouveau venu reste à l'hôte.

### Construction, meubles, achat et démontage de bâtiments 🟡 (implémenté, à vérifier en jeu)
- **Le joueur** (hôte comme client) construit comme d'habitude : mode construction, il pose un
  bâtiment ou un meuble (lit, coffre, machine, table…) dans une maison à nous. Chez un client,
  **rien n'est construit par son jeu** : la pose part à l'hôte, dont le jeu bâtit le chantier, puis
  chaque joueur (celui qui l'a posé compris) bâtit le même chantier au même endroit. Ce que l'hôte
  pose part de la même façon chez tout le monde.
- **Avancement** : les ouvriers construisent chez l'hôte ; l'avancement du chantier, sa fin, la
  pause et le démontage sont imposés aux clients (chaque seconde ce qui change, tout toutes les
  10 s). Le jeu d'un client ne fait jamais avancer ni démonter un chantier de lui-même. L'ordre
  « construire » d'un client part à l'hôte comme les autres ordres (le chantier y est retrouvé par
  type et endroit).
- **Suspendre / reprendre un chantier** (bouton « PAUSE CONSTRUCTION » du panneau, branche
  `fix-client-suspend-build`, **à tester en jeu**) : chez l'hôte, son jeu le fait et l'état part avec
  les états de chantier. Chez un client, le clic est demandé à l'hôte (`BuildAction` genre `Pause`,
  l'état voulu : 1 en pause, 0 repris) ; son panneau le montre tout de suite, l'hôte l'écrit (chantier
  à nous et pas fini, sinon « Ce chantier est déjà terminé. » / « Ce bâtiment n'est pas à nous. ») et
  l'envoie à tous dans l'instant. Un refus est défait chez le client au prochain envoi complet (10 s
  au plus). Jusqu'à la 0.3.13 le clic d'un client ne changeait que sa copie : les ouvriers de l'hôte
  continuaient. Avec un hôte 0.3.13 ou plus ancien, la demande est ignorée.
- **Démontage** : un client qui confirme « démonter » le demande à l'hôte, dont le jeu le fait ;
  un bâtiment détruit pour de bon chez l'hôte (démonté, détruit) disparaît chez tout le monde.
- **Amélioration** (bouton « UPGRADE » du panneau, 0.3.7 ; fermes et murs 0.3.10) : chez un client, le clic est
  demandé à l'hôte, qui améliore le bâtiment avec la fonction du jeu ; chaque client rejoue ensuite l'amélioration
  sur sa copie. Un clic de l'hôte est rejoué de même. Le niveau suivant est un chantier : les ouvriers le bâtissent
  comme un autre. Les classes qui ont leur propre amélioration (ferme, mur) passent par la leur.
  **Vérifié en jeu le 07/12** (`coop_test.py defenses`, vitesse 1) : le client pose et bâtit un Mur Improvisé avec son
  perso (même avancement et mêmes matériaux des deux côtés), son UPGRADE en fait le Mur Défensif II chez l'hôte et chez
  lui ; une Tourelle Harpon et un Mannequin Exerc. sont améliorés par le client puis par l'hôte, identiques partout, et
  la tourelle vise le même point chez le client. **Pas encore vérifié** : le perso du client qui bâtit le niveau
  amélioré, qui prend une tourelle finie et qui s'entraîne sur un mannequin fini (le test manquait de matériaux), ni
  aux vitesses 2 et 3.
- **Achat** : un client qui confirme l'achat d'un bâtiment à vendre le demande à l'hôte, qui vérifie
  l'argent et achète ; ensuite chaque client rejoue l'achat avec la fonction du jeu (le bâtiment
  devient à nous, portes comprises). Un achat fait par l'hôte est rejoué de même.
- **Fonctionnement** : le mode construction finit par appeler `RootObjectFactory::createBuilding`
  avec les valeurs finales (modèle, position relative au terrain ou au bâtiment parent, rotation,
  ville, plan du bâtiment dont c'est un meuble, bâtiment où il se trouve, étage). Le mod capte ces
  valeurs et chaque machine appelle la même fonction avec les mêmes valeurs, puis ce que le mode
  construction fait à un bâtiment neuf. Les bâtiments ont un autre handle sur chaque machine : ils
  sont nommés par type et endroit, plus un netId donné par l'hôte.
- **Emplacement valide** : le mode construction refuse lui-même un endroit invalide (aperçu
  rouge : eau ou acide, pente, ville, dans ou sur un autre bâtiment…) ; un client n'envoie donc que
  des poses que son jeu a acceptées. L'hôte refait en plus les vérifications du jeu sur chaque pose
  demandée par un client (ville, intérieur d'un bâtiment, autre bâtiment au même endroit, sol dans
  l'eau ou l'acide, pente : docs/MOTEUR.md section 10) : une pose refusée n'est bâtie nulle part,
  le journal de l'hôte dit pourquoi (« refused: invalid spot (in water or acid …) ») et le joueur
  reçoit « Impossible de construire X ici : dans l'eau ou l'acide. ». La commande de test
  `buildplace` passe par la même vérification. Pas refaits par l'hôte (il faudrait l'aperçu du
  jeu) : collision exacte des empreintes, personnages dans le passage, nœuds d'usage, étage.
- **Jauge des matériaux** (0.3.1) : les matériaux apportés au chantier (chez l'hôte) sont envoyés
  aux clients (message 87) : la jauge du chantier les montre chez tout le monde.
- **Collision** (0.3.1) : un bâtiment fini en cours de partie n'avait pas de collision (on le
  traversait) tant que sa zone n'était pas rechargée : le jeu crée ses corps physiques éteints et
  ne les allume qu'à sa mise à jour d'état (vt 0xE0), que la fin du chantier n'appelle pas. Le mod
  l'appelle une fois le bâtiment fini, chez le client comme chez l'hôte (rien si le jeu l'a déjà
  fait). Les bâtiments de la sauvegarde en ont dès leur chargement.
- **Arrivée en cours de partie** : les bâtiments posés avant sont dans la sauvegarde envoyée ;
  l'hôte envoie aussitôt l'état de tous ceux qu'il suit.
- **Limites, à vérifier en jeu** :
  - les objets « is node » (posés par une autre fabrique du jeu) ne passent pas par ce chemin ;
  - le chemin des meubles posés à un étage (« plan d'étage ») n'est qu'en partie compris ;
  - la ville d'un bâtiment est retrouvée par son handle : si elle ne se résout pas, le bâtiment est
    construit sans ville ;
  - après la pose, l'hôte ne refait pas l'enregistrement de navigation des murs que fait le mode
    construction (les murs posés par un client peuvent gêner les PNJ autrement chez l'hôte).

### Portes, serrures, crochetage 🟡 (implémenté, à vérifier en jeu)
- **Le joueur** voit chaque porte comme chez l'hôte : ouverte ou fermée (avec l'animation et le son
  du jeu), verrouillée ou non, défoncée. Les serrures des meubles (coffres, cages, chaînes) suivent
  aussi : un coffre verrouillé chez l'hôte l'est chez tout le monde.
- **Ses actions** :
  - ordres sur une porte (ouvrir, fermer, crocheter, verrouiller, déverrouiller, défoncer) : comme
    tous les ordres, ils partent à l'hôte, dont le jeu les exécute avec le personnage du joueur ;
    le résultat (porte ouverte, serrure crochetée ou non, expérience) revient comme tout changement ;
  - boutons du panneau d'une porte (« Ouvrir / Fermer », « Verrouiller ») : le clic part à l'hôte,
    qui appuie sur le même bouton dans son jeu ;
  - un coffre verrouillé ne s'ouvre pas pour un client : message « C'est verrouillé : il faut
    d'abord crocheter la serrure. ».
- **Fonctionnement** :
  - toutes les 0,5 s, l'hôte lit les portes et serrures à moins de 40 m de chaque membre de
    l'escouade et envoie celles qui ont changé ; toutes les 5 s, il les envoie toutes ;
  - le client retrouve chaque objet par type et endroit (les handles diffèrent d'une machine à
    l'autre) et impose l'état de l'hôte, puis le réimpose toutes les 3 s (zone chargée plus tard,
    changement local) ;
  - chez un client, le jeu ne peut plus ouvrir, fermer, verrouiller ni déverrouiller une porte de
    lui-même (hooks sur `openDoor`, `closeDoor`, `lockDoor`, `unlockDoor`) ;
  - (0.3.2) une porte fermée chez le client alors que celle de l'hôte reste « en fermeture » (ou
    ouverte / « en ouverture ») est déjà juste : elle n'est plus réappliquée toutes les 3 s ; une porte
    que le jeu du client ne veut pas tourner est laissée après 3 essais, jusqu'au prochain changement
    chez l'hôte (une ligne de journal au lieu de centaines).
- **À vérifier en jeu** (expérience `doors`) : que les portes sont bien dans la grille des
  bâtiments de la zone (sinon elles ne seraient pas trouvées), le crochetage par un client, le
  bouton du panneau, le coffre verrouillé.
- **Limites** : une porte fermée chez l'hôte peut rester ouverte un court instant chez le client
  (le temps du message) ; un personnage du client ne passe jamais une porte que l'hôte a laissée
  fermée.

### Prisons, cages, chaînes, esclavage, peines 🟡 (implémenté, à vérifier en jeu)
- **Le joueur** voit chaque personnage enfermé, enchaîné ou réduit en esclavage comme chez
  l'hôte : dans la même cage, dans la pose de la cage, avec les menottes, le statut d'esclave (et
  sa faction maître), l'état « prisonnier évadé » ou « enlevé », et la peine de prison en cours.
  À la libération, tout revient à la normale partout. Cela vaut pour les joueurs comme pour les
  PNJ (prisonniers des camps d'esclavagistes, des prisons des villes).
- **Fonctionnement** :
  - l'hôte relit deux fois par seconde la captivité de chaque personnage suivi et envoie ce qui
    change (`Captives`), plus tous les captifs toutes les 5 s (joueur arrivé en retard, perte) ;
  - le client retrouve la cage chez lui « par type et endroit » et y met son personnage avec la
    fonction du jeu (`setPrisonMode`) : position, pose, occupation de la cage ;
  - (0.3.2) le journal du client dit chaque changement une seule fois, avec le meuble (un lit compte
    comme « caged »), et 6 lignes par 10 s au plus (une ville qui se couche, c'est des dizaines de
    changements d'un coup) ; l'état est quand même imposé à chaque fois ;
  - les autres états (menottes, propriétaire, esclavage, faction, évadé, enlevé, peine) sont
    écrits directement : l'objet « menottes » arrive, lui, avec l'inventaire ;
  - (0.3.4, à vérifier en jeu) toutes les 2 s, chaque copie que l'hôte ne tient dans rien est sortie
    du lit ou de la cage où elle serait encore chez le client (`IWorld::EnsureFree`), pas seulement
    quand le « free » arrive ; une copie présente depuis moins de 6,5 s attend d'abord l'envoi complet
    de l'hôte (un dormeur chargé dans son lit avec la sauvegarde l'est aussi chez l'hôte). Journal :
    « was still in its bed here while the host has it free: taken out », ou « IT STAYS IN » ; commande
    de test `localbed`, expérience `bedfree` ;
  - le jeu du client ne peut plus mettre ni sortir de cage, enchaîner ou changer le statut
    d'esclave de lui-même (hooks) ; un personnage que l'hôte tient en cage n'est plus corrigé en
    position (pas de bagarre de position), et un K.-O. en cage ne le fait pas tomber hors de la
    cage.
- **Évasions et libérations** : crocheter la cage ou les menottes, s'évader, ouvrir la cage d'un
  autre, le porter dehors : ce sont des ordres, qui partent déjà à l'hôte et y sont exécutés par
  son jeu ; le changement d'état revient ensuite chez tout le monde. (L'état des serrures
  elles-mêmes relève du lot « portes et serrures ».)
- **Limites / à vérifier en jeu** : l'animation exacte en cage (celle du meuble) ; le cas d'une
  cage introuvable chez le client (journalisé une fois) ; les champs de la peine de prison
  (`BountyManager` +0x98 / +0xA0) sont déduits de la disposition voisine vérifiée, pas lus en jeu.

### IA hostile qui porte et emprisonne les joueurs 🟡 (implémenté, à vérifier en jeu)
- **Porter** : synchronisé pour tous les personnages, PNJ compris (vérifié dans le code : la
  cible portée part dans les instantanés pour chaque entité, et le client la porte pareil).
- **Emprisonner, enchaîner, réduire en esclavage** : c'est le jeu de l'hôte qui le fait ; l'état
  arrive chez les clients comme ci-dessus. Le personnage du joueur reste là où l'hôte le garde ;
  les ordres de son joueur partent à l'hôte, dont le jeu décide (il refuse de sortir d'une cage
  fermée).

### Combat à distance : arcs, arbalètes, harpons, tourelles 🟡 (implémenté, à vérifier en jeu)
- **Le joueur** voit chaque tir de l'hôte chez lui : le tireur lâche son carreau au même moment,
  et le projectile part de la même arme **sur la même trajectoire** que chez l'hôte (y compris
  sa déviation aléatoire). Les blessures restent celles de l'hôte (santé synchronisée) : chez le
  client, ce que touche le projectile ne fait aucun dégât.
- **Fonctionnement** :
  - le jeu tire avec `GunClass::shoot`, qui prend un projectile dans la réserve du jeu, le place
    au bout de l'arme et l'oriente vers le point visé, avec une déviation au hasard. Le
    projectile vole ensuite dans le sens de son orientation ;
  - chez l'hôte, un hook sur `shoot` note chaque tir : le tireur, sa cible, le point visé,
    l'orientation exacte du projectile au départ, et la tourelle s'il s'agit d'une tourelle ;
  - le message `Shots` part aussitôt aux clients ;
  - chez un client, le même hook refuse les tirs que son jeu déciderait seul. KenshiCoop tire celui
    de l'hôte avec la même arme, puis remet le projectile sur la trajectoire de l'hôte ;
  - le point visé par chaque personnage en combat à distance part 5 fois par seconde quand il
    change (message `Ranged`). Le client l'impose à chaque image, pour que le haut du corps vise
    le même endroit ;
  - les tourelles proches des joueurs envoient le point vers lequel elles tournent. Le client
    tourne la sienne avec la fonction de visée du jeu.
- **Tourelles** : un client peut ordonner à son personnage de prendre une tourelle. L'ordre part
  à l'hôte comme les autres ordres sur un meuble, la tourelle étant retrouvée par type et endroit.
  Ses tirs et sa visée arrivent ensuite comme ci-dessus.
- **Limites, à vérifier en jeu** :
  - le client tire avec l'arme que son personnage a en main localement. S'il n'en a pas (arme pas
    encore prête dans le jeu du client), le tir n'est pas montré ; il est compté dans `shots`
    (`nogun`) ;
  - le rechargement montre les animations de l'hôte. Les munitions consommées localement
    reviennent à l'état de l'hôte par la synchro des inventaires ;
  - la visée imposée et le canon des tourelles (son pointeur, cherché au premier usage) restent
    à confirmer en jeu.

### Factions, relations, primes, crimes 🟡 (implémenté, à vérifier en jeu)
> **Primes jamais écrites dans le jeu du client** depuis le 10/10 : tous les clients plantaient à
> l'apparition d'une prime. Le client garde la copie de l'hôte et l'affiche dans la fenêtre
> **Diplomatie** (Ctrl+Shift+F). Les relations, elles, sont écrites dans son jeu.
- **Le joueur** voit partout les mêmes relations de sa faction avec chaque faction (écran des
  factions du jeu : valeur, alliance, guerre, paix), dans les deux sens (ce que chaque faction pense de la
  faction du joueur compte pour les PNJ et l'interface). Il voit aussi le même rang et la même
  réputation, et, pour chaque personnage de l'escouade (ceux des clients compris), les mêmes primes
  (montant par faction, crimes), le crime en cours, la peine de prison restante et le laissez-passer.
- **Fenêtre Diplomatie** (Ctrl+Shift+F, hôte et clients, en français) : les relations de la
  faction du joueur avec chaque faction telles que l'hôte les a (valeur, état « allié / neutre /
  ennemi / en guerre » calculé comme le jeu : allié = alliance ou relation ≥ 50, ennemi = relation
  ≤ −30), le rang et la réputation, les primes et peines de chaque perso de l'escouade, et le monde
  (guerres entre factions, chefs morts ou emprisonnés, villes changées).
- **Nouvelles dans le panneau** (hôte et clients, en français, à chaque changement venu de l'hôte) :
  « Diplomatie : X vous considère maintenant comme ennemi (relation −60) », « Diplomatie : X est en
  guerre contre vous », « Prime : Bob est recherché par X (3000 cats) », « Prime : Bob n'est plus
  recherché par X ».
- **Ce qui change les relations et les primes** quand c'est un perso d'un client qui agit : tout se
  passe dans le monde de l'hôte, qui fait jouer le perso du client. Attaquer ou tuer des membres
  d'une faction, libérer des esclaves ou des prisonniers, aider dans un combat, les répliques et
  issues de quête d'une conversation (`Dialogue::_doActions`), payer sa prime, commercer, assassiner
  un chef, livrer une cible à un poste de police (la récompense est une action de dialogue : l'argent
  arrive par la synchro de l'argent) : le jeu de l'hôte applique l'effet **une fois**, chez lui, et
  il part à tous par les messages ci-dessous. Chez un client, les points de décision sont refusés
  (`affectRelations`, `setRelation`, `setCrime`, `assignBountyForCrimes`, `_doActions`, événements de
  dialogue, IA) : rien n'est appliqué deux fois.
- **Gardes** : ce sont les gardes de l'hôte qui reconnaissent un perso recherché (prime de l'hôte) ;
  ils agissent dans son monde et cela se voit chez tout le monde. Ceux du client n'agissent pas.
- **Fonctionnement** :
  - l'hôte relit chaque seconde les relations de la faction du joueur et les primes de l'escouade ;
    il envoie `Factions` / `Bounties` dès qu'une valeur change, à tout le monde, plus un envoi
    complet toutes les 15 s et à chaque joueur qui arrive ;
  - le client impose les **relations** à son jeu (écriture directe ; une relation absente est créée
    avec la fonction du jeu), à l'arrivée du message puis toutes les 2 s : si le jeu local les a
    changées au-delà du bruit (0,5 point de relation ou de confiance, 1 % de force), elles reviennent
    à celles de l'hôte. L'hôte n'envoie lui aussi qu'un vrai changement (au-delà de ce même bruit) ;
  - les **primes et crimes ne sont pas écrits dans le jeu du client** : il garde la copie de l'hôte
    (fenêtre Diplomatie, commande `bounty`) et vide toute prime ou tout crime que son propre jeu crée.
    Une prime dans le jeu du client réveille sa police (gardes, chasseurs de primes) contre un perso
    que l'hôte pilote : tous les clients plantaient quelques secondes après une nouvelle prime ;
  - le journal de l'hôte note chaque changement (« relations: … now -80 at war », « bounty: … wanted
    by … for 1500 cats », « crime: … », « prison: … »).
- **Limites** :
  - l'écran de personnage du jeu du client n'affiche pas les primes (son jeu n'en a pas) : elles
    sont dans la fenêtre Diplomatie ;
  - la victime d'un crime en cours (un PNJ précis) n'est pas envoyée, seulement la faction.
- **Test en jeu** : `python tools/coop_test.py factions` (voir [TESTS.md](TESTS.md)).

### Diplomatie : factions entre elles, chefs, villes 🟡 (implémenté, tests unitaires ; à vérifier en jeu)
- **Le joueur** voit partout le même monde que l'hôte : les guerres et alliances entre factions
  (déclarées par le jeu après la mort d'un chef, un dialogue, une campagne), l'état des personnages
  uniques (chefs de faction, PNJ nommés : vivant, mort, emprisonné, et si ce sont les joueurs), et les
  villes (faction propriétaire, ville prise, détruite ou remplacée par les états du monde).
- **Pourquoi c'est important** : les « états du monde » du jeu (`WorldEventStateQuery`) ne dépendent
  que de l'état des personnages uniques et des relations de la faction du joueur. Les variantes de
  villes, les conditions de dialogue et les campagnes les testent. Avec les mêmes états que l'hôte,
  le jeu du client prend les mêmes décisions quand il les évalue (en chargeant une zone, par exemple).
- **Fonctionnement** (message `Diplomacy`, en trois parties, chacune envoyée quand elle change et
  en entier à un joueur qui arrive ; relue toutes les 3 s chez l'hôte) :
  - **relations entre deux factions** (aucune n'étant celle du joueur) : l'hôte note toutes les paires
    quand il commence à héberger (la sauvegarde que chaque client charge les contient) et n'envoie que
    celles qui ont changé depuis (drapeaux, ou relation d'au moins 1 point). Une paire envoyée reste
    suivie (retour à la paix compris) ;
  - **personnages uniques** : la table du jeu (`UniqueNPCManager`) entière : mort / vivant /
    emprisonné et « par les joueurs ». Le client écrit l'état de l'hôte dans sa table (une entrée
    absente est créée comme le fait le chargement d'une sauvegarde) et remet « vivant » une entrée
    que l'hôte n'a pas ;
  - **villes** : faction propriétaire et variante appliquée. Le client applique la variante de l'hôte
    avec la fonction du jeu (`TownBase::setOverride`) puis le propriétaire (`TownBase::setFaction`).
    Une ville qui a une variante chez le client et aucune chez l'hôte est laissée (le jeu n'a pas de
    retour en arrière) et notée au journal ;
  - le client réimpose toutes les 3 s (son jeu ne doit pas dériver) ; le journal note les corrections
    (« diplomacy: N … values set to the host's »).
- **Nouvelles** (hôte et clients, en français) : « Diplomatie : guerre entre X et Y », « fin de la
  guerre », « X et Y sont alliés », « Monde : Tinfist est mort (de la main des joueurs) », « Monde :
  … est emprisonné par les joueurs », « Monde : Squin appartient maintenant à … », « Monde : Squin a
  changé (…) ». Le journal a la même chose en anglais (« diplomacy: », « world: »).
- **Limites, à vérifier en jeu** :
  - une paire de factions que l'hôte n'a jamais changée n'est pas réimposée chez le client (elle
    n'est pas envoyée). Le jeu du client ne peut pas la changer lui-même (ses points de décision sont
    refusés), sauf `FactionRelations::declareWar` (`0x6B3000`), appelée par la vtable, non détournée ;
  - une ville que l'hôte n'a pas encore « décidée » (zone jamais chargée chez lui) reste telle que le
    jeu du client la décide, avec les mêmes états du monde ;
  - le choix de la variante d'une ville au chargement d'une zone est déterministe (la plus lourde des
    variantes dont les états du monde sont vrais) : il devrait être le même partout, l'envoi de
    l'hôte corrige sinon ;
  - les bâtiments d'une ville détruite ou prise viennent de la décision du jeu au chargement de la
    zone, pas de la synchro (seuls ceux des joueurs sont synchronisés par le lot E).
- **Test en jeu** : `python tools/coop_test.py diplomacy` (voir [TESTS.md](TESTS.md)). Test
  unitaire `TestDiplomacy`.

### Carte, minicarte, repères des joueurs, pings 🟡 (implémenté, à vérifier en jeu)
- **Une couleur par joueur**, la même partout et chez tout le monde (`kc::PlayerColor`,
  `common/include/kc/colors.h`) : or (l'hôte), bleu, vert, magenta, orange, cyan, blanc, violet.
  Le rouge est réservé aux ennemis.
- **Carte du monde** (l'onglet CARTE de la fenêtre de gestion du jeu, ouverte par son bouton « MAP »
  à côté de la barre d'escouade ou par la touche « carte » des réglages du joueur ; le mod n'en
  suppose aucune : dans la partie de l'utilisateur, M est la caméra libre) : par-dessus la carte du jeu, chaque joueur voit **tous les persos
  de tous les joueurs** (gros point : le perso du joueur, petit : une recrue), à la couleur de leur
  joueur, même ceux qui sont très loin de lui (hors de la zone que son jeu a chargée). En rouge,
  les **escouades hostiles qui nous visent** : un raid ou une vague d'attaque du jeu dont la cible
  est notre faction (cercle qui pulse), une escouade qui se bat contre un de nos persos, ou une
  escouade que le jeu marque « ennemie » à moins de ~250 m d'un de nos persos ; le nombre de
  persos au-dessus. (0.3.6) Seules celles qui **nous attaquent ou montent un raid** sont un point
  rouge ; une escouade seulement proche dont la faction est « ennemie » (relation ≤ −30, ce qui
  rend rouge le point du jeu : `MapScreen::getMarkerColor` → `FactionRelations::isEnemy`), mais qui
  ne nous attaque pas (patrouille de la Nation Sacrée qui passe), est un **anneau creux beige**. (0.3.5, branche `night-stream`, à vérifier en jeu : `farraid`) Un raid loin de
  tout joueur suit la route que le jeu lui fait prendre (position de son escouade, pas celle de ses
  persos restés là où leur zone s'est déchargée) ; un raid sans aucun perso chargé est montré aussi,
  « loin, effectif inconnu ». Une **légende** dans le coin de la carte ; au survol d'un point, une
  **infobulle** : nom, joueur (ou « recrue »), état, **distance** depuis le perso sélectionné. Les
  points suivent la carte quand on la fait glisser ou qu'on zoome (projection du jeu, relue à
  chaque image).
- **Minicarte** ronde dans un coin (au choix) ou **où l'on veut**, centrée sur le perso sélectionné (sinon le sien),
  nord en haut ou tournant avec la caméra ; fond : la carte du jeu (`GUI_Map.dds`) découpée dans le
  cercle, sinon une grille. Persos des joueurs, ennemis, pings (flèche sur le bord quand ils sont
  hors du cercle), repère « N », échelle en mètres, boutons + / − et molette au survol, infobulles.
  Cachée au menu, pendant les chargements, dans l'éditeur de personnage et quand l'écran de
  gestion (carte, escouades…) est ouvert. Ctrl+Shift+N l'affiche ou la cache ; zoom, coin,
  rotation retenus dans `KenshiCoop.ini` (`[ui]`).
- **Minicarte déplaçable et redimensionnable** : clic gauche maintenu sur le disque et glisser la
  déplace (le clic gauche sur la minicarte n'avait aucun usage ; le clic molette et l'Alt+clic
  restent aux pings, la molette au zoom, les boutons + / − au zoom). Un clic sans bouger de plus de
  3 px ne change rien. La **poignée** sur le bord en bas à droite, ou **Ctrl+molette** au survol, la
  redimensionne (50 % à 250 % de la taille normale, jamais plus grande que l'écran). Pendant le
  glissé, le bord s'allume, la souris est capturée (`SetCapture`) et le jeu ne reçoit aucun clic
  (procédure de fenêtre et filtre DirectInput, comme au survol) ; le curseur du jeu continue de
  bouger. La capture se coupe d'elle-même si l'overlay ne dessine plus (0,5 s), si la minicarte
  disparaît ou si le relâchement a été manqué. La position est gardée en **fractions de l'écran**
  (`minimap_x`, `minimap_y` : le centre du cercle) et la taille en facteur (`minimap_size`) : elle
  survit à un redimensionnement de la fenêtre ; la minicarte reste toujours entière à l'écran
  (repère N, échelle et boutons compris, `PlaceMinimap` dans `plugin/map_view.h`). Dans
  « Affichage », choisir un **coin** l'y remet (le menu affiche « position libre » après un
  glissé) ; **« Réinitialiser la position »** la remet dans son coin à sa taille normale.
  Infobulles en français. `mapscene minicarte` donne en plus `fx=`, `fy=`, `size=` (réglages) et
  `drawn=`, `pos=x,y`, `r=`, `free=`, `drag=`, `screen=` (ce que l'overlay a dessiné, en pixels).
- **Noms au-dessus des têtes à la couleur du joueur** (0.3.4, à vérifier en jeu) : un seul nom par
  perso, jamais deux l'un sur l'autre.
  - Le **nom que le jeu écrit lui-même** au-dessus de la tête (`CharacterNameTag`, texte `NameText`
    de `Kenshi_CharacterNamePanel.layout`) prend la **couleur du joueur** pour **tous** ses persos
    (principal et secondaires) ; un perso sélectionné garde un nom plus clair (le jeu le met en blanc
    au lieu de gris). Le reste du nom du jeu ne change pas : texte, icône de discrétion, lumière,
    place. Un perso qui n'est à aucun joueur (hors du flux de carte), un PNJ, ou le réglage éteint :
    couleur du jeu (rendue à la mise à jour suivante).
  - Le **perso principal** de chaque joueur (celui créé pour lui ou qui porte son nom, sinon son
    premier) a en plus un **petit cadre** à sa couleur autour de son nom (dessiné par l'overlay
    autour du texte du nom relu dans l'interface du jeu à chaque image ; pas de cadre quand le nom est
    caché, loin, ou sous une fenêtre du jeu).
  - **Quand le jeu n'affiche pas les noms** (son option « Afficher les noms des persos » éteinte, ou
    pas de nom pour ce perso, ou un nom que **le jeu ne met pas à jour** : son widget pas encore fait,
    ou le jeu met à jour les autres noms mais pas celui-là depuis plus de 30 images — 13/10, chez le
    client 1, le perso d'un joueur arrivé après lui ; ce perso, copie faite chez ce client sous un
    autre handle que celui de l'hôte, est suivi par le handle de sa copie pour son cadre) : l'overlay écrit lui-même le **nom du perso** à la couleur du joueur,
    juste au-dessus de sa tête (projeté avec la caméra du jeu), encadré pour le perso principal.
  - L'ancien repère (curseur + nom du **joueur**) est retiré : il se superposait au nom du jeu.
  - Chaque machine (hôte et clients) colore les persos de tous les joueurs d'après le flux de carte
    de l'hôte (`MapMarkers`, propriétaire et perso principal) ; seuls ceux debout dans son monde.
  - Moteur : détour de `CharacterNameTag::<update>` (`0x6E8100`, docs/MOTEUR.md « Noms au-dessus
    des têtes ») ; quand le jeu vient de remettre sa couleur (drapeau +0x18), la couleur du joueur est
    remise dans la même image (pas de clignotement), sinon seulement quand elle change.
  - Réglage : « Noms des persos à la couleur de leur joueur » (`head_markers`, section « Affichage »).
  - Test : `mapscene tetes` (`why=` pour un nom écrit par l'overlay : `off`, `notag`, `notupdated`,
    `nowidget`) ; journal « names above heads: … » à chaque changement (2 s au plus), avec le nombre
    de noms que le jeu ne met pas à jour.
- **Barre d'escouade** : le portrait des persos des joueurs reçoit un cadre à la couleur du joueur
  (dessiné par l'overlay sur la partie visible du portrait, relue dans le jeu à chaque image) ; les
  recrues gardent le cadre normal. Pas de cadre pour une case cachée (cases recyclées par la liste),
  coupée par le défilement, ou sous une fenêtre du jeu (fenêtre de gestion, inventaire…).
- **Fenêtre déplacée ou redimensionnée** : les rectangles lus dans l'interface du jeu (MyGUI) sont
  convertis à chaque image de la taille de la vue MyGUI vers celle du tampon d'affichage (celle où
  l'overlay dessine), axe par axe ; la souris, elle, va des pixels de la fenêtre (DPI compris) à ceux
  du tampon. Aucune position n'est gardée d'une image à l'autre.
- **Pings** : Ctrl+clic molette ou Alt+clic sur la carte, sur la minicarte ou sur le sol (sur la
  carte et la minicarte le clic molette seul suffit ; dans la vue 3D il faut Ctrl, le clic molette
  seul ne fait que tourner la caméra). Sans autre touche : « Aller ici » ; Maj : « Danger /
  ennemis » ; Alt (avec Ctrl+clic molette) ou Ctrl (avec Alt+clic) : « Butin » ; les deux : « À l'aide ». Le ping apparaît chez
  tout le monde à la couleur et au nom de son joueur : sur la carte, la minicarte et en 3D au-dessus
  du point avec la distance ; il s'efface en 10 s. Au plus un ping toutes les 0,5 s et 5 en même
  temps par joueur (le plus ancien part). Un ping ne change rien au monde. Pas de son (aucun son
  d'interface simple trouvé dans le jeu).
- **Réglages** : fenêtre Multijoueur, section « Affichage » (carte, noms à la couleur des joueurs, barre d'escouade,
  minicarte, rotation, coin, « Réinitialiser la position », pings) ; tout est retenu dans `KenshiCoop.ini`.
- **Fonctionnement** : l'hôte envoie trois fois par seconde à tout le monde (`MapMarkers`) la
  liste des joueurs, la position de chaque perso de l'escouade avec son joueur et s'il est « son »
  perso (celui créé pour lui ou qui porte son nom ; sinon son premier perso), et les escouades
  hostiles (au plus 128 persos, 32 escouades). La carte, la minicarte, les noms colorés et la barre de
  chaque joueur, l'hôte compris, en sont tirés ; un perso présent dans le monde local est placé à
  sa position locale (fluide). Un ping de client part à l'hôte (`MapPing`), qui vérifie le rythme
  et le renvoie à tous. **Protocole 33.**
- **Journal** : ouverture / fermeture de l'écran de carte (et la raison quand rien n'y est dessiné :
  écran de gestion fermé, autre onglet, réglage…), rectangle de l'image, nombre de marqueurs dessinés,
  nombre de cadres de la barre (cachés, coupés, sous une fenêtre), tailles du tampon, de la fenêtre,
  de la vue MyGUI et DPI quand elles changent ; au plus une ligne par seconde ou deux.
- **Limites / à vérifier en jeu** : tout (aucun essai en jeu encore) ; un raid lointain encore
  « abstrait » (escouade pas chargée chez l'hôte) n'est pas montré ; le sol d'un ping 3D est pris
  plat à la hauteur du perso centré ; la projection 3D (origine de rendu mobile de Kenshi, docs/MOTEUR.md § 11) n'est pas encore vérifiée en jeu ; une fenêtre du jeu posée
  sur l'écran de carte n'en cache pas les marqueurs ; un Alt+clic gauche ne va plus au jeu tant que les pings sont
  actifs ; hors session (partie solo) la minicarte montre l'escouade locale, sans ennemis ni pings.

### Précision des PNJ lointains 🟡 implémenté, à vérifier en jeu
- Loin de l'escouade du client (plus de 300 unités), le jeu ne déplace un personnage que quelques
  fois par seconde et garde sa propre idée de sa position : le rappel progressif n'y tient pas. Le
  client le replace donc sur la position de l'hôte (téléportation) jusqu'à 4 fois par seconde dès
  qu'il s'en écarte de plus d'1 unité.
- Test : expérience `farnpc` (pire écart des marcheurs lointains, objectif < 3 unités).

### Joueurs éloignés, précision des PNJ lointains 🟡
- Avec `interest_radius=0` (défaut), l'hôte suit **chaque** personnage actif de son jeu, où
  qu'il soit. Un joueur à l'autre bout de la carte garde donc sa zone simulée par l'hôte.
- **Diffusion par joueur (0.3.1, à vérifier en jeu)** : chaque client ne reçoit l'état que des PNJ
  autour de **ses** persos et des membres de l'escouade près d'eux (`stream_radius`, 3000 : le
  groupe avec lequel il joue, l'hôte compris s'il est à côté) ; il ne recrée
  que ceux-là, 2 par image au plus ; une doublure que son jeu décharge sans cesse revient de plus
  en plus tard ; une zone où il lui manque des PNJ 15 s de suite lui est renvoyée toute seule
  (sans pause ni clic de l'hôte) ; les chiffres de dégâts de ses combats arrivent même quand la
  caméra de l'hôte n'est pas sur lui. Limite : la caméra d'un client posée loin de tous ses persos
  ne fait pas venir la foule de cet endroit.
- **Attaquants (0.3.2, à vérifier en jeu)** : qui combat un perso envoyé à un joueur lui est envoyé
  aussi (en plus de « ce que combat un perso envoyé part avec lui »), et un client recrée, même loin
  de ses persos, un PNJ qui combat un membre d'escouade de n'importe quel joueur : en suivant de la
  caméra le combat d'un autre joueur, on voit qui le frappe. Le reste de la foule de cet endroit
  ne vient toujours pas (il faudrait envoyer la caméra du client : changement de protocole).
  Expérience `attackers`.
- **PNJ que l'hôte n'envoie plus (« en sommeil », 0.3.3 lot 3b, gelés en 0.3.4 : à vérifier en jeu)** :
  un PNJ resté chez le client mais que l'hôte ne lui envoie plus (loin de ses persos) passe à la mise à
  jour lointaine du jeu (moins chère : les FPS de nass4). En 0.3.4 il reste **figé là où l'hôte l'avait
  en dernier** : ni destination, ni combat, arrêté s'il marche, remis à sa place s'il s'en écarte de plus
  de 8 unités (`IWorld::HoldStill`). Avant, le jeu du client le faisait marcher vers sa dernière
  destination connue (ou sa cible de combat) : nass4 voyait près de lui des bandits restés loin chez
  l'hôte (12/10 vers minuit). Commande de test `dormant` (écart maximal, combien à plus de 20 unités) ;
  point « les copies en sommeil ne bougent pas » de `farfps`.
  **0.3.5 (branche `night-stream`, à vérifier en jeu : `farsquads`)** : remises en place à plat, deux au
  plus par position de l'hôte, puis la copie reste là où le jeu la garde (le 16/10, ~54 000 remises de
  copies que le jeu gardait à 9, 48 ou 68 unités : un étage) ; remise seulement si elle part vraiment.
- **Gens autour des autres joueurs (0.3.5, branche `night-stream`, à vérifier en jeu : `farsquads`)** :
  tous les persos de tous les joueurs (toutes leurs escouades, l'hôte compris) partent à tous, partout,
  comme avant ; les PNJ autour d'eux partent maintenant aussi aux autres joueurs, **à faible cadence**
  (position toutes les 2 à 10 s, santé toutes les 5 à 30 s) : en regardant l'escouade d'un autre joueur
  au loin, les gens autour bougent au lieu de rester figés. Ils restent sur la mise à jour lointaine du
  jeu (pas de coût de FPS), ne sont jamais recréés ni comptés manquants. Un membre d'escouade que l'hôte
  n'a pas mis à jour depuis 15 s compte dans « membres de l'escouade manquants ».
- **PNJ locaux en trop dans les escouades de l'hôte (0.3.5, branche `night-stream`, à vérifier en jeu)** :
  le jeu d'un client ne peut plus ajouter ses propres membres à une escouade de l'hôte ; ceux déjà là
  sont retirés quand une copie de l'hôte reste debout dans l'escouade (commande `extras`).
- **Copie disparue puis revenue (0.3.4)** : chaque copie qui quitte le jeu du client puis revient
  (recréée, adoptée, rechargée) est dite dans le journal avec le temps d'absence (« copy of the host's
  … back here (made) 2.1 s after it left our game ») ; une copie qui n'est pas revenue 20 s après,
  alors que l'hôte l'envoie près de nos persos, est signalée une fois (« still not back »). Un
  inconnu du jeu local n'est plus retiré quand il est dans la même escouade locale qu'une de nos
  copies (le corps posé par nass4 avait disparu chez rob une seconde après le retrait d'un tel
  bandit).
- L'expérience `far` du harnais compare un combat à environ 5 km de l'escouade de l'hôte avec le
  même combat à côté.
- **Limite connue** : le jeu ne déplace les PNJ lointains que quelques fois par seconde. Ceux qui
  marchent loin des joueurs peuvent être décalés de quelques dizaines de centimètres à 1 ou 2 m.
- **PNJ autour d'un client loin de l'hôte (à vérifier en jeu, `faraway --clients 3`)** : « lointain »
  veut dire hors de la vue de la caméra ; l'hôte met dans la vue les PNJ près des persos d'un client,
  et le client les copies que l'hôte pilote (`hk_charUpdateView`) : les deux jeux les déplacent avec
  la même mise à jour complète (mêmes sols, mêmes murs, chaque image). Un dialogue demandé par un
  client loin de la caméra de l'hôte est lancé par l'hôte quand le perso est arrivé
  (`UpdatePendingTalks`). Un autre ordre de ce perso annule cette marche vers le PNJ, mais un ordre
  refusé par l'hôte (cible absente chez lui…) ne l'annule plus (0.3.4) ; le marchand d'une ville chargée après l'arrivée du client reçoit le
  bâtiment de ses comptoirs (`GiveShopHome`, cherché autour des comptoirs).

### Recherche, fabrication, mines et machines, énergie 🟢 (protocole 34 ; fabrication vérifiée en jeu le 23/11)
- **Ce qui existait avant** : rien de propre à la recherche ni à la fabrication. Les ordres
  (travailler une machine, miner) passaient déjà par l'hôte, et l'inventaire d'un établi n'était
  synchronisé que pendant qu'un joueur l'avait ouvert. Chez le client, les opérateurs d'une mine
  restaient à 0/3 (le jeu ne les ajoute que par l'IA, coupée chez lui) et l'énergie était calculée
  par son propre jeu.
- **Recherche (arbre technologique)** : une seule recherche pour la faction, celle de l'hôte :
  technologies connues, plans lus, file dans l'ordre, avancement, niveau du banc. Le client
  l'impose à son jeu (les technologies terminées le sont aussi chez lui : menu de construction et
  listes de fabrication débloqués) ; son jeu ne recherche, ne paie et ne termine rien lui-même.
  Ajouter, retirer une technologie dans la fenêtre Recherche, ou « apprendre » un plan, devient une
  demande à l'hôte, au nom d'un perso du joueur ; l'hôte vérifie (banc assez grand, artefacts et
  livres présents, pas déjà en file ni connue ; le plan est dans l'inventaire de ce perso) et son
  jeu consomme une seule fois. Deux joueurs qui ajoutent la même technologie : une seule fois en
  file, payée une fois ; le second reçoit « Cette recherche est déjà dans la file. ». Réordonner la
  file à la souris n'est pas transmis (l'ordre de l'hôte revient).
- **Établis** (armes, armures, arbalètes, sacs, robotique, forge) : les ordres de fabrication
  (objet, matériau, répéter) sont ceux de l'hôte ; ajouter, retirer, répéter dans la fenêtre
  Fabrication devient une demande, exécutée par l'hôte dans l'ordre d'arrivée (deux joueurs sur le
  même établi : le dernier l'emporte, partout). Avancement de chaque ordre identique. Le
  personnage qui travaille l'établi est celui du joueur, par un ordre (travail) qui passe par
  l'hôte.
- **Inventaires des machines** (établis, banc de recherche, mines, fermes, générateurs…) : celles
  suivies sont synchronisées chez tous les joueurs, ouvertes ou non (entrées et sorties). Une machine
  qui n'est pas aux joueurs (feu de camp, mine du monde) n'est suivie que tant qu'un perso de joueur
  la travaille ; quand l'hôte l'oublie, les clients l'oublient aussi (0.3.4). Seul le joueur qui a
  ouvert une machine peut y prendre ou y mettre quelque chose.
- **Mines et machines** : qui travaille chaque machine (nombre et noms dans sa fenêtre), barre de
  progression et quantité produite : ceux de l'hôte. Plus de joueurs que de places : le jeu de
  l'hôte décide, tout le monde voit le même résultat.
- **Énergie** des avant-postes : sortie de chaque générateur, marche / arrêt, consommation, charge
  des batteries, alimenté ou non, totaux du panneau de la base : ceux de l'hôte ; le jeu du client
  ne calcule plus le réseau d'une ville dont il a reçu les totaux. Interrupteurs marche et batterie
  du panneau : demande à l'hôte.
- **Pas fait** : les totaux de stockage et de nourriture / eau de la base (aucun panneau du jeu
  trouvé pour eux ; ils se déduisent des inventaires, synchronisés) ; le choix du produit d'un
  bâtiment de production autre qu'un établi (les bâtiments de production de Kenshi ont un produit
  fixe).
- Expérience `research` (« recherche : … », « fabrication : … », « mine : … », « energie : … »),
  test unitaire `TestWorkshop`.
- **Vérifié en jeu le 23/11** (expérience `craft`, copie de la partie du 16/11, 25/28, voir docs/TESTS.md) :
  ordres mis en file par le client ; arme, armure de cuir et cuir tanné faits par ses persos, vêtement et
  armure lourde par ceux de l'hôte ; ouvrier, avancement, courant et contenu des établis identiques des deux
  côtés (modèle, matériau, fabricant, niveau, qualité) ; objet pris par le perso du client. Une arme se commande
  avec son modèle (ce que passe la fenêtre du jeu). Reste à voir : le clic réel dans la fenêtre Fabrication d'un
  client, arbalètes et robotique, et la ligne « ville » des totaux d'énergie (`machine … town=` absente même
  dans la vraie base, alors que chaque établi reçoit bien son courant).

### Travaux de base aux persos de chaque joueur (postes) 🟡 (v0.3.2, protocole 36 ; corrigé dans le code, à tester en jeu)
- **Comment l'ordre arrive** : clic droit sur le poste (tâche 87 « utiliser », ou 152 sans place
  d'opérateur ; `AddOrder` / `NewTask` / `TaskNearest`), Maj + clic droit ou panneau Tâches (`NewTask`
  ou `AddJob` avec `shift` : un travail permanent), croix et glisser du panneau (`RemovePermajob`,
  `MovePermajob`, `RemoveJob`), bouton JOBS (ordre permanent 15 : fait ou non les travaux de la liste). Tout part à l'hôte (`Command`), qui
  vérifie le propriétaire (`Authorize` / `AdmitActor`) puis la cible (`TaskTargetAllowed`) et donne
  l'ordre à ce perso seul. Postes couverts par la table : ferme (champ, hydroponie, ferme de mod :
  `FarmBuilding`), puits / collecteur / réservoir, cuisinière, four, moulin, brasserie, distillerie,
  raffinerie, mine et filon, établis, banc de recherche, générateur, éolienne, batteries, tourelles
  (une machine : fonction de bâtiment non nulle, hors lit, cage, boutique, décor) ; transport et
  rangement 88-94, 113, 114, 151, 184, 241, 247 (sans cible, une machine, un stockage, un objet) ;
  bâtisseur 125, construire 2, matériaux 71, réparer 95 ; médecin 58, secours 105 / 142 / 148.
- **Qui** : son propre perso ; une recrue « à personne » : n'importe quel joueur, pour ces travaux
  de base (`kc::IsBaseWorkTask`) comme pour ses réglages d'IA ; le perso d'un autre joueur : refusé,
  « Action refusée : ce personnage n'est pas le tien ».
- **Travail permanent = Maj + clic droit, comme en solo (v0.3.4)** : le jeu fait d'un clic droit un
  travail permanent quand **Maj** est tenue (`newPlayerTaskSelectedCharacters` lit la touche
  lui-même). Jusqu'à la 0.3.3 la touche du client n'arrivait jamais à l'hôte, dont le jeu lisait la
  touche **du joueur de l'hôte** : le travail d'un client n'était permanent que si l'hôte tenait Maj
  à ce moment (les « jobs » de nass4 et Geoffrey le 12/10), jamais pour rob. Maintenant le client lit
  sa touche et l'envoie (`Command.shift`), l'hôte exécute l'ordre avec elle (puis remet la sienne) :
  pas de changement de protocole. Le perso du client reçoit aussi le travail tout de suite chez lui
  (panneau Tâches), gardé 5 s en attendant la liste de l'hôte. Maj + clic droit sur un stockage
  donne le travail permanent « ranger » (124) au lieu d'ouvrir le coffre, comme en solo.
- **Le bouton JOBS** (ordre 15) ne crée aucun travail : éteint, le perso ne fait aucun de ceux de sa
  liste (« If this is disabled then the character won't do any of the jobs listed »).
- **Machine pleine** : le jeu met le travail permanent dans la liste même sans place libre
  (`OrdersReceiver::addJob` ne regarde pas les places) ; le perso s'y met dès qu'une place se libère.
  Le même travail sur la même cible n'est jamais ajouté deux fois. Vu en jeu le 13/10 chez un client
  (`clientjobs`) : Maj + clic droit sur le filon plein ajoute le travail chez l'hôte et chez le client,
  et quand un mineur part, le perso du client y va **de lui-même** ; un combat en cours passe avant
  (il se bat d'abord, comme en solo).
- **Ce que le joueur apprend (chat, v0.3.4)** : l'hôte compare la liste du perso avant et après
  l'ordre et la machine visée (`kc::WorkOrderNote`) : travail permanent ajouté mais toutes les places
  prises (il attendra), rien à faire pour l'instant, JOBS éteint, déjà dans sa liste, pas de travail
  permanent possible sur cette cible ; ordre ponctuel sur une machine où ce perso travaille déjà
  (rob, 12/10 : 60 clics sans réponse), pleine, ou sans travail (ferme qui pousse, banc sans
  recherche en file : le jeu arrête aussitôt la tâche ponctuelle). Chaque message dit comment faire
  un travail permanent : « Maj + clic droit (bouton JOBS allumé) ».
- **Clics répétés** : le même ordre (même perso, même tâche, même cible, même Maj) cliqué plusieurs
  fois part à l'hôte au plus une fois par seconde (journal client : « clicked again within 1000 ms:
  not sent again »). Les boutons de la barre et le panneau Tâches ne sont jamais retenus.
- **Ce que tout le monde voit** (la machine tourne chez l'hôte) : nombre et noms des ouvriers,
  marche, énergie, barre de progression, quantité produite, ordres de fabrication, inventaire
  d'entrée et de sortie (synchronisé, ouvert ou non), listes de tâches (`JobState`), et pour une
  ferme ses cultures : étape, plants récoltés, pousse, pourriture, nettoyage. Le client récolte les
  mêmes plants que les fermiers de l'hôte, replante quand l'hôte replante et cale la pousse de ses
  plants sur celle de l'hôte.
- **Bâtiment d'un joueur chez un autre** : retrouvé par son netId de pose, puis par type et endroit.
  Une machine loin de tous nos persos n'est pas chargée chez nous : appliquée en arrivant (journal :
  « not loaded here yet »).
- Tests : `TestWorkstationOrders`, `TestWorkshop`, `TestSquadWindow`, `TestClientJobs` (v0.3.4) ;
  expériences `workstations` et `clientjobs` (v0.3.4 ; 13/10 : 15/17 et 43/45, les échecs venaient
  du test, corrigé, voir CHANGELOG : un poste sans rien à faire n'a pas d'ouvrier, le test met une
  recherche en file).

### Statistiques des joueurs 🟡 (v0.3.5, tests unitaires ; expérience `playerstats` et onglet à vérifier en jeu)
- **Ce que voit le joueur** : dans la fenêtre de gestion du jeu (celle de la carte, ouverte par le
  bouton « MAP »), un **onglet « JOUEURS »** à côté de CARTE, FACTION, RECHERCHE, ESCOUADES,
  DIALOGUE, IA. Sur le parchemin de l'onglet DIALOGUE (même habillage, `Kenshi_WordWrap`, avec sa
  barre de défilement), un bloc par joueur de ce monde : son nom **à sa couleur** (assombrie pour se
  lire sur le parchemin) s'il est en ligne, en gris sinon, « (en ligne) » / « (hors ligne) », « hôte »
  pour l'hôte ; puis :
  - temps de jeu, nombre de sessions, première et dernière session (date) ;
  - distance parcourue par ses persos, K.-O. subis, morts ;
  - personnages (ceux qu'il commande maintenant), recrues, meilleure compétence (nom et niveau) ;
  - commerce (cats gagnés et dépensés), objets fouillés ;
  - constructions lancées, recherches lancées.
  Les joueurs en ligne d'abord (par numéro), puis les autres, le plus récent d'abord. Le texte se
  met à jour quand l'onglet est affiché et que les chiffres changent, sans perdre l'endroit où on a
  fait défiler. Hôte et clients voient la même chose.
- **Qui compte, et comment** : l'hôte seul (il fait tourner tous les persos et exécute les demandes
  des clients). Un joueur est reconnu par son compte Steam (`steam:<id>`, la même clé que pour lui
  rendre ses persos, `Session::PlayerKey`), sinon par son nom ; son dernier nom est gardé. L'hôte
  est un joueur comme les autres (sa clé : son compte Steam). Deux fois par seconde
  (`Session::HostStats`, `common/src/session_stats.cpp`) :
  - **temps de jeu** de l'hôte et de chaque joueur dans le monde (de la fin de son chargement à son
    départ ; une image figée plus de 5 s ne compte que 5 s), dernière session ;
  - **distance** : pour chaque perso de l'escouade, le pas depuis la lecture précédente, compté pour
    le joueur qui le commande à ce moment. Un pas plus long que ce qu'un perso peut courir
    (`kc::DistanceStep` : 200 unités par seconde de jeu × vitesse du jeu, + 10) est un saut (TP admin,
    resync, zone rechargée) : pas compté ; ni les pas d'un perso à terre, porté ou mort, ni le bruit
    sous 0,5 unité. En pause : 10 unités au plus. Une unité ≈ 10 cm ;
  - **K.-O. et morts** : le drapeau inconscient ou mort de la santé qui s'allume (le premier regard
    sur un perso ne compte rien) ;
  - **personnages** de chaque joueur ; toutes les 5 s, la **meilleure compétence** de ses persos (le
    niveau entier le plus haut jamais vu, `StatNameFr`).
  Aux endroits où l'hôte exécute : **commerce** (`HostTradeOp` : achat payé → dépensé, vente →
  gagné), **objets fouillés** (`HostInvOp` : un objet qui passe d'un coffre, d'un corps ou d'un
  animal à un de ses persos ou à son sac, en quantité), **constructions** (`HostBuildings` : une
  pose bâtie, l'hôte compris), **recherches** (`HostWorkshopRequests` : mise en file acceptée),
  **recrues** (`RecruitJoined` : PNJ recruté dans sa conversation, animal acheté), **sessions**
  (début de l'hébergement, `FinishJoin`).
- **Non compté** (pas mesurable de façon fiable avec ce que l'hôte a) : le commerce, la fouille,
  les recherches et les recrues **de l'hôte lui-même** (ils se font dans son jeu, sans passer par le
  mod ; l'onglet ne les affiche pas pour lui) ; les **ennemis mis K.-O. ou tués** (le jeu ne garde pas
  d'attaquant facile à lire : à étudier) ; les **membres perdus** (pas de champ « membre coupé » connu
  dans `HealthPartStatus`).
- **Sauvegarde** : un fichier texte par monde, `KenshiCoop_stats\<sauvegarde>.txt` dans le dossier
  de Kenshi (`kc-player-stats 1`, un bloc `player … end` par joueur, voir `kc/player_stats.h`). Le
  nom est celui de la sauvegarde que l'hôte a chargée (`SaveManager` +0xB0, lu quand le monde est
  prêt) ; quand l'hôte sauvegarde sous un autre nom (pas une sauvegarde automatique), les
  statistiques suivent ce nom (crochet `SaveManager::save`). Une nouvelle partie jamais
  sauvegardée : `nouvelle partie.txt`. Écrit **par fichier temporaire puis renommage** (un plantage
  pendant l'écriture laisse l'ancien) : à l'hébergement (relu), **toutes les minutes**, au **départ
  d'un joueur**, à la **fin de la session** et quand le nom change. Le fichier d'avant le premier
  enregistrement de la partie est copié en `.bak`. Un joueur qui revient dans ce monde (même
  session ou plus tard) **continue ses totaux** : une session de plus, mêmes chiffres.
- **Réseau** : message `PlayerStats` (66, hôte → client, fiable) : tous les joueurs du monde, à
  l'arrivée d'un joueur puis toutes les 10 s s'ils ont changé. **Pas de changement de version du
  protocole** : un client 0.3.4 ignore un type inconnu (`PeekType` le refuse, `OnPacket` l'oublie
  sans rien couper), comme `BuildMaterials` en 0.3.1.
- **Commandes de test** : `pstats` (les chiffres, une ligne), `pstatssave` (écrit le fichier, rend
  son chemin), `pstatsui [state|select|text]` (l'onglet). Expérience `playerstats`.
- **Sans accents** dans l'onglet : les polices de Kenshi n'ont que les codes 32-126 et 8127-8217
  (`kenshi_fonts.xml`), une lettre accentuée ne s'afficherait pas ; le texte passe par
  `kc::FoldAccents` (« Premiere », « competence »…).
- **À vérifier en jeu** : l'onglet (place des huit boutons, texte et couleurs lisibles), le nom de la sauvegarde lu à +0xB0 après un chargement depuis le menu « Continuer », la
  distance à vitesse 3.

### Non vérifiés
- Recrutement par dialogue.
- Ces actions tournent chez l'hôte, mais rien ne garantit encore que leur résultat apparaît
  correctement chez les clients.
