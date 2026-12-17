# Guida alla Stampa 3D — ESP32-S3 Desk Clock

Profili UltiMaker Cura generati per:
- **Versione Cura rilevata:** UltiMaker Cura `5.14.1` (`setting_version = 27`)
- **Stampante attiva:** Anycubic i3 Mega (`definition = anycubic_i3_mega`, profilo base `normal`)
- **Materiale:** ELEGOO PLA+ Bianco (`208 °C` ugello / `60 °C` piatto, ventola `100%`)
- **Ugello:** `0,4 mm`

> **Nota sui file STL:** usare sempre i file nella cartella **`Stl Files/`** (aggiornati al `17/12/2026` con `Corpo1.stl`, `Coperchio_Posteriore.stl` e `Knob_EC11_6mm.stl` verificati).

---

## 1. Come importare i 4 profili in UltiMaker Cura

1. Apri **UltiMaker Cura 5.14** e verifica che la stampante selezionata sia **Anycubic i3 Mega**.
2. Dal menu in alto vai su **Preferenze → Configura Cura…** (oppure premi `Ctrl + ,`).
3. Nella colonna di sinistra seleziona **Profili**.
4. Clicca su **Importa**, entra nella cartella `cura_profiles/` del progetto e seleziona uno alla volta i 4 file:
   - `DeskClock_01_Corpo1.curaprofile`
   - `DeskClock_02_Coperchio_e_Base.curaprofile`
   - `DeskClock_03_Placca_e_Knob.curaprofile`
   - `DeskClock_04_Diffusore_LED.curaprofile`
5. Chiudi la finestra: i 4 profili saranno subito disponibili nel menu a tendina **Profilo** della schermata principale.

---

## 2. Tabella di stampa (STL → Profilo → Orientamento)

| File STL esatto da usare | Profilo Cura da selezionare | Orientamento consigliato sul piatto |
| :--- | :--- | :--- |
| `Stl Files/Corpo1.stl` | **DeskClock_01_Corpo1** | In piedi sulla base inferiore (orientamento naturale). Il brim da `4 mm` previene il warping agli angoli; i supporti ad albero *solo sul piatto* sostengono gli sbalzi senza sporcare le sedi M3 interne. |
| `Stl Files/Coperchio_Posteriore.stl` | **DeskClock_02_Coperchio_e_Base** | Sdraiato piatto con la **faccia posteriore esterna sul piatto** (usare lo strumento *Seleziona faccia da allineare al piano di stampa* se il modello si carica in verticale). Nessun supporto necessario. |
| `Stl Files/Base_Inferiore.stl` | **DeskClock_02_Coperchio_e_Base** | Piatto con la **faccia inferiore esterna sul piatto** (già orientato correttamente sull'asse Z). Nessun supporto necessario. |
| `Stl Files/Placca_Display.stl` | **DeskClock_03_Placca_e_Knob** | Sdraiato piatto con la **faccia anteriore estetica sul piatto** (allineare la faccia frontale al piano di stampa) per una finitura frontale liscia e snap-fit precisi senza supporti. |
| `Stl Files/Knob_EC11_6mm.stl` | **DeskClock_03_Placca_e_Knob** | Capovolta di **180°** con la **faccia superiore chiusa piatta sul piatto** (il modello è già dritto sull'asse Z): il foro D-shaft guarda verso l'alto e il colletto inferiore (`Ø 15 mm`) restringe verso l'interno, quindi si stampa senza alcun supporto. |
| `Stl Files/Diffusore_Base_LED.stl` | **DeskClock_04_Diffusore_LED** | Piatto sul piatto di stampa (già orientato correttamente in Z, spessore `2,8 mm`). Le `10` pareti con `0%` infill garantiscono una diffusione uniforme della luce LED senza ombre interne. |

---

## 3. Riepilogo rapido dei parametri chiave

| Profilo | Layer | Pareti | Infill | Supporti | Adesione | Parete est. |
| :--- | :---: | :---: | :---: | :--- | :--- | :---: |
| `DeskClock_01_Corpo1` | `0.20 mm` | `3` | `20%` Gyroid | Albero (`buildplate`, Z `0.2 mm`, interfaccia `55%`) | Brim `4 mm` | `28 mm/s` |
| `DeskClock_02_Coperchio_e_Base` | `0.20 mm` | `3` | `20%` Gyroid | Disattivati | Skirt | `28 mm/s` |
| `DeskClock_03_Placca_e_Knob` | `0.16 mm` | `3` | `20%` Gyroid | Disattivati (`slicing_tolerance = middle`) | Skirt | `25 mm/s` |
| `DeskClock_04_Diffusore_LED` | `0.20 mm` | `10` | `0%` | Disattivati | Skirt | `30 mm/s` |
