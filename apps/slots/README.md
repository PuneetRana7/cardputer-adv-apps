# slots

A slot machine for the M5Stack Cardputer ADV. **Play money only: no real money, no network.**

* 3 reels with spin animation (the reels decelerate and stop one after another), 3 visible rows.
* Bet **1 / 5 / 10** coins. Bet 1 plays the middle line; bets 5 and 10 play 5 lines (3 rows and 2 diagonals), 1 or 2 coins per line.
* Pays: three of a kind (lemon 12, cherry 10, orange 20, plum 30, bell 60, BAR 150, **777 = JACKPOT x500** of the line stake), a cherry on the left reel x1, two cherries x3.
* Return to player is 93.9% (exact, over all 24^3 stops, the same for every bet). The test also simulates 1,000,000 spins.
* Sound on every reel tick, stop and win; **M** toggles it (saved).
* Coins are saved in NVS (namespace `slots`) after every spin. Start purse: 100.
* **Daily bonus**: with an empty purse, press ENTER to get 50 coins, once per calendar day (RTC date). If the RTC has no valid date, every power-on counts as a new day.

Keys: **ENTER / SPACE / BtnA** spin (press during a spin to stop it at once), **;** and **.** change the bet, **M** sound.

## Build and test

```sh
pio run                 # firmware
pio test -e native      # rules, RTP, animation, bonus, saved state
tools/screens/render.sh out.png 4   # PNG of sample screens (needs Google Chrome)
```
