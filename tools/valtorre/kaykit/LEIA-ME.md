# Modelos da KayKit

Personagens do pacote **KayKit — Skeletons** (Kay Lousberg, https://kaylousberg.com), licença **CC0** (domínio
público): `Skeleton_Minion`, `Skeleton_Rogue`, `Skeleton_Mage`, `Skeleton_Warrior` e as animações do mesmo
esqueleto (`Rig_Medium_General`, `Rig_Medium_MovementBasic`). Enviados pelo dono do projeto pelo tablet.

`tools/valtorre/kaykit.py` junta as animações dentro de cada personagem (Idle, Walk, Attack, Hit, Jump), simplifica a
malha (as hordas têm dezenas deles) e põe no lugar dos mortos-vivos gerados por código:

| No jogo            | KayKit            |
|--------------------|-------------------|
| Esqueleto          | Skeleton_Minion   |
| Carniçal           | Skeleton_Rogue    |
| Espectro           | Skeleton_Mage     |
| Cavaleiro Ossudo   | Skeleton_Warrior  |

O ataque usa a animação *Throw* (o pacote `Rig_Medium_CombatMelee` tem golpes de espada de verdade).
