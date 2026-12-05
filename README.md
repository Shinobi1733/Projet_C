# Smart Parking — gestion intelligente d’un parking

**Version : 2.5.0**

Smart Parking est une application de gestion de parking réalisée en C. Elle comprend une application hôte de bureau (GTK 4) et une interface web destinée aux clients. L’hôte contient le moteur du parking et sert le site web sur le port **8880**.

## Vue d’ensemble

- **L’hôte** configure le parking, gère les entrées et sorties, suit les files et les places, applique les règles de stationnement et affiche les statistiques.
- **Le client** utilise le site web depuis l’ordinateur hôte ou un téléphone connecté au même réseau local. Il crée son profil, rejoint la file, choisit une place et suit son séjour.
- **Le moteur C** est la source de vérité pour l’état du parking : les choix des clients sont vérifiés par l’hôte avant d’être appliqués.

## Parcours du client

1. **Créer ou modifier son profil** : saisir un identifiant, choisir le type et les champs de la plaque, puis sélectionner un type de véhicule dans l’arbre. Le profil et le thème du site sont mémorisés dans le navigateur utilisé.
2. **Choisir les préférences** : indiquer le besoin d’une place accessible, l’acceptation éventuelle d’une place standard, et le mode de paiement simulé.
3. **S’abonner au VIP, si souhaité** : le tarif mensuel est configurable par l’hôte (30 TND par défaut). L’interface exige le mode carte et une référence de carte non vide. L’abonnement peut être annulé depuis le site.
4. **Entrer dans le parking** : appuyer sur « S’inscrire au parking ». Le véhicule rejoint la file VIP ou visiteurs, ou la demande est refusée si la plaque existe déjà, si la file est pleine ou si aucune place ne peut convenir.
5. **Obtenir une place** : une fois admis, un client utilisant le téléphone choisit une place libre sur la carte. L’hôte confirme le choix et la carte se met à jour. Un véhicule sans téléphone peut être placé par l’algorithme ou par l’opérateur.
6. **Terminer le séjour** : consulter l’état et le montant estimé, puis quitter le parking depuis le site ou avec l’aide de l’opérateur. Les réservations VIP se confirment par « Je suis arrivé ».

L’interface actualise l’état périodiquement. Si deux clients sélectionnent la même place presque simultanément, l’hôte n’accepte que le premier choix valide ; l’autre client doit actualiser la carte et choisir une autre place.

## Travail de l’hôte

Au premier lancement, l’onglet **Paramètres** permet de configurer les blocs et leur taille, les places VIP et accessibles, les files, les voies d’entrée, les tarifs, le délai de réservation, les frais de sécurité et le tarif VIP. La configuration peut ensuite être modifiée depuis l’application.

Les autres onglets servent à :

- **Carte** : voir les places libres, occupées, VIP et accessibles, et guider un véhicule vers une place.
- **Entrées / sorties** : inscrire un véhicule, choisir un client récent pour préremplir son identifiant et sa plaque, ou sélectionner un véhicule déjà présent (file, place ou réservation) pour l’horodater, le guider ou clôturer son séjour.
- **Files** : consulter les files VIP et visiteurs, les véhicules qui cherchent une place et les réservations. L’admission peut être manuelle ou automatique.
- **Statistiques** : choisir une date enregistrée pour consulter les séjours terminés, les recettes, la durée moyenne et la répartition des types de véhicules.
- **Journal** : consulter les événements récents du parking.

Les VIP sont servis avant les visiteurs. Avec trois voies, un véhicule compatible peut dépasser une tête de file bloquée. Une place incorrecte déclenche un avertissement ; trois erreurs consécutives ou l’expiration du délai de tolérance envoient une alerte de sécurité. L’opérateur peut guider le véhicule ou l’aider à quitter le parking.

## Règles et éléments simulés

Le programme reproduit certains comportements d’un parking pour les besoins d’une démonstration ; il ne remplace pas un système de paiement ou un équipement réel.

| Fonction | Comportement dans la simulation |
|---|---|
| Paiement du stationnement | Calcul d’un forfait et d’un tarif horaire. Le mode carte conserve une **référence**, pas un numéro de carte ; aucun paiement bancaire n’est effectué. |
| Abonnement VIP | Tarif mensuel modifiable, activation avec une référence de carte, annulation et estimation quotidienne calculée comme `nombre de VIP × tarif mensuel / 30`. Aucun prélèvement réel n’a lieu. |
| Facturation par jour | Les séjours sont découpés à minuit pour les changements de tarif. Les montants, frais et paiements anticipés sont des valeurs simulées. |
| Horloge de démonstration | Le bouton **+1 h** avance l’horloge simulée afin d’essayer la facturation, les délais de réservation et les alertes. |
| Sécurité | Les erreurs de place, le délai de tolérance et les frais (10 TND par défaut) modélisent une intervention ; aucun service de sécurité n’est contacté. |
| Abonnement et réservation | Les abonnements coûtent 30 TND par mois par défaut. Une réservation VIP commence la facturation immédiatement et expire après 30 minutes par défaut. |
| Accès par QR code | Le code ouvre l’adresse web de l’hôte pour les appareils sur le même réseau local ; il ne crée pas de compte client. |

### Plaques et véhicules

Le formulaire web prend en charge les familles de plaques tunisiennes suivantes : standard et commerciale, location, gouvernementale, militaire, diplomatique, temporaire, résident étranger temporaire et essai concessionnaire. Les champs et l’aperçu sont adaptés au format choisi ; la plaque normalisée sert à reconnaître le véhicule dans le parking.

L’arbre de véhicules contient **20 types** : vélos et scooters manuels ou électriques, motos et cyclomoteurs électriques ou à carburant, voitures compactes et SUV à carburant, hybrides ou électriques, puis véhicules lourds (au moins six places ou fourgons/minifourgons) à carburant, hybrides ou électriques.

## Installation, compilation et lancement

### Linux

Prérequis : compilateur C, CMake 3.20 ou plus, GTK 4, `pkg-config` et les outils de ressources GLib. Sur Debian/Ubuntu :

```bash
sudo apt install build-essential cmake pkg-config libgtk-4-dev
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/Projet_C
```

Le paquet Debian Linux est aussi disponible dans les ressources de la version publiée.

### Windows

La version publiée fournit une archive **Windows x64** comprenant l’exécutable et ses DLL d’exécution, dont le chargeur Vulkan. L’exécutable utilise le sous-système graphique Windows. Décompresser l’archive complète puis lancer `Projet_C.exe`.

Une compilation depuis les sources nécessite l’environnement **MSYS2 UCRT64**, GTK 4 et les outils CMake/Ninja. L’archive publiée reste le moyen le plus simple d’essayer le programme.

### Application web et réseau local

L’application web est démarrée par l’hôte sur `http://localhost:8880`. Pour l’utiliser depuis des téléphones, activer l’option d’accès au réseau local dans **Paramètres** et ouvrir l’adresse LAN affichée par l’hôte, ou partager le QR code. Les appareils doivent être sur le même réseau Wi-Fi.

**Précaution :** l’accès LAN de démonstration n’utilise ni compte authentifié ni mot de passe. Ne pas exposer le serveur à Internet et ne l’utiliser que sur un réseau de confiance.

## Données conservées

Les données de l’hôte sont dans le répertoire utilisateur `smart-parking` :

- Linux : `~/.local/share/smart-parking/` par défaut (ou `$XDG_DATA_HOME/smart-parking/` si `XDG_DATA_HOME` est défini).
- Windows : `%LOCALAPPDATA%\smart-parking\`.

Le répertoire contient `parking.cfg` (configuration), `history.dat` (séjours terminés) et `vip-subscriptions.txt` (abonnements actifs). Les véhicules, files et séjours en cours sont conservés en mémoire et ne sont pas restaurés après fermeture de l’application. Les profils clients et le thème sont enregistrés séparément dans le stockage local du navigateur ; ils ne sont pas synchronisés entre appareils.

Les statistiques quotidiennes sont construites à partir des dates présentes dans `history.dat`. Le stockage existant ne conserve pas l’historique des estimations quotidiennes de revenus VIP : cette estimation est disponible pour aujourd’hui, pas pour les jours historiques.
