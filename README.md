# 🃏 Poker Dealer Button Firmware

Firmware for the **JC3636K518C** ESP32-S3 round knob display (the red Guition puck from AliExpress).

---

## How to Build & Flash (No Computer Software Needed)

### Step 1 — Create a GitHub Account
Go to [github.com](https://github.com) and sign up for a free account if you don't have one.

---

### Step 2 — Create a New Repository
1. Click the **+** button (top right) → **New repository**
2. Name it: `poker-button`
3. Set it to **Public**
4. Click **Create repository**

---

### Step 3 — Upload the Files
You need to upload these files keeping the same folder structure:

```
poker-button/
├── .github/
│   └── workflows/
│       └── build.yml
├── PokerButton/
│   └── PokerButton.ino
└── README.md
```

**On your phone or computer:**
1. In your new repository, click **Add file** → **Upload files**
2. Upload `PokerButton.ino` first — GitHub will ask for a folder name, type `PokerButton`
3. For the workflow file, you'll need to create it manually:
   - Click **Add file** → **Create new file**
   - In the filename box type: `.github/workflows/build.yml`
   - Paste the contents of `build.yml` into the editor
   - Click **Commit new file**

---

### Step 4 — Watch It Build
1. Click the **Actions** tab in your repository
2. You should see a workflow run called **Build Poker Button Firmware** start automatically
3. Wait about 2–3 minutes for it to finish (green checkmark = success)

---

### Step 5 — Download the .bin File
1. Click on the completed workflow run
2. Scroll down to **Artifacts**
3. Click **PokerButton-firmware** to download a ZIP file
4. Unzip it — you'll find `PokerButton.ino.bin` inside

---

### Step 6 — Flash to Your Device
1. Open **Google Chrome** on any computer (Chrome only — Safari won't work)
2. Go to [https://espressif.github.io/esptool-js/](https://espressif.github.io/esptool-js/)
3. Plug your device into the computer via USB-C
4. Click **Connect** → select your device's COM port
5. Set flash address to `0x0`
6. Click **Choose File** and select `PokerButton.ino.bin`
7. Click **Program**
8. Wait ~30 seconds — done! The device will reboot automatically.

---

## Controls

| Action | What it does |
|--------|-------------|
| Rotate knob | Scroll through game list |
| Press knob (on list) | Select game |
| Press knob (on ready screen) | Start 5 second timer |
| Press knob (during countdown) | Add 5 more seconds (snooze) |
| ROADBLOCK screen appears | Time's up — no snooze! |
| Press knob (on ROADBLOCK) | Return to game list |

## Games & Card Info

| Game | Cards |
|------|-------|
| Hold Em | 2 cards |
| Omaha | 2 cards |
| Big O | 2 cards |
| Carnival | 2 cards |
| Golden Shower | 2 cards |
| Irish | 2 or 3 cards |
| Welsh | 2 or 3 cards |
| Wallace | 2 or 3 cards |
| Throw Em | 2 cards |
| Circle | 2 or 3 cards |
| Circle Jerk | 2 or 3 cards |
| Stonehenge | 2 or 3 cards |
| Nuke | 4, 6, 10 to buy |
| Andy | 3, 5 to buy |
| Andrew | 4, 6, 10 to buy |
