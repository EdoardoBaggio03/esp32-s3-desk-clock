# Guida alla Stampa 3D — ESP32-S3 Desk Clock

Profili UltiMaker Cura generati per:
- **Versione Cura rilevata:** UltiMaker Cura `5.14.1` (`setting_version = 27`)
- **Stampante attiva:** Anycubic i3 Mega (`definition = anycubic_i3_mega`, profilo base `normal`)
- **Materiale:** ELEGOO PLA+ Bianco (`210 °C` primo layer → `205 °C` dal layer 2 / piatto `60 °C` costante, ventola `0%` sul primo layer → `100%` dal layer `4`)
- **Ugello:** `0,4 mm`

> **Nota sui file STL:** usare sempre i file nella cartella **`Stl Files/`** (aggiornati al `17/12/2026` con `Corpo1.stl`, `Coperchio_Posteriore.stl` e `Knob_EC11_6mm.stl` verificati).

> **Promemoria piatto Ultrabase e adesione senza brim:**
> - Prima di fare lo slice, **sposta sempre i pezzi lontano dai due punti scheggiati al centro del piatto** per evitare distacchi, irregolarità sulla faccia estetica o strappi del primo layer.
> - I profili dei pezzi rimanenti usano **`skirt` (3 linee)** al posto del `brim` per evitare sbordi sui bordi estetici: se un angolo tendesse ad alzarsi, applica un **velo sottile di colla stick lavabile** sul piatto pulito prima di avviare la stampa.

---

## 1. Come importare i profili in UltiMaker Cura

1. Apri **UltiMaker Cura 5.14** e verifica che la stampante selezionata sia **Anycubic i3 Mega**.
2. Dal menu in alto vai su **Preferenze → Configura Cura…** (oppure premi `Ctrl + ,`).
3. Nella colonna di sinistra seleziona **Profili**.
   - **Importante:** elimina i vecchi profili (`DeskClock_02_Coperchio_e_Base`, `DeskClock_03_Placca_e_Knob`, `DeskClock_04_Diffusore_LED`) prima di re-importare quelli aggiornati per evitare duplicati con suffisso `#2`.
   - `DeskClock_01_Corpo1` **non è stato modificato** (pezzo già stampato).
4. Clicca su **Importa**, entra nella cartella `cura_profiles/` del progetto e seleziona i profili da importare:
   - `DeskClock_01_Corpo1.curaprofile` *(invariato)*
   - `DeskClock_02_Coperchio_e_Base.curaprofile` *(aggiornato)*
   - `DeskClock_03_Placca_Display.curaprofile` *(nuovo — separato dal Knob)*
   - `DeskClock_03_Knob.curaprofile` *(nuovo — separato dalla Placca)*
   - `DeskClock_04_Diffusore_LED.curaprofile` *(aggiornato)*
5. Chiudi la finestra: i 5 profili saranno subito disponibili nel menu a tendina **Profilo** della schermata principale.

---

## 2. Tabella di stampa (STL → Profilo → Orientamento)

| File STL esatto da usare | Profilo Cura da selezionare | Orientamento consigliato sul piatto |
| :--- | :--- | :--- |
| `Stl Files/Corpo1.stl` | **DeskClock_01_Corpo1** *(invariato)* | Già stampato — in piedi sulla base inferiore con brim da `7 mm` e supporti ad albero *solo sul piatto*. |
| `Stl Files/Coperchio_Posteriore.stl` | **DeskClock_02_Coperchio_e_Base** | **Faccia esterna in giù (sul piatto)** (usare *Seleziona faccia da allineare al piano di stampa* se il modello si carica in verticale). **Nessun supporto.** |
| `Stl Files/Base_Inferiore.stl` | **DeskClock_02_Coperchio_e_Base** | **Lato appoggio in giù (sul piatto)** (già orientato correttamente sull'asse Z). **Nessun supporto.** |
| `Stl Files/Placca_Display.stl` | **DeskClock_03_Placca_Display** | **Faccia anteriore in su (retro verso il piatto)**. **Supporti ad albero attivi** (`buildplate`) sotto le rientranze posteriori; la stiratura rifinisce sia il piano frontale sia la cima della cornice rialzata da `2 mm`. |
| `Stl Files/Knob_EC11_6mm.stl` | **DeskClock_03_Knob** | **In piedi** (**foro D verso il piatto**, cappuccio superiore in alto). **Nessun supporto**; la stiratura rifinisce la sommità della manopola. |
| `Stl Files/Diffusore_Base_LED.stl` | **DeskClock_04_Diffusore_LED** | **Faccia esterna in giù (sul piatto)**. **Nessun supporto.** Le `10` pareti con `0%` infill garantiscono una diffusione uniforme della luce LED senza ombre interne. |

---

## 3. Riepilogo rapido dei parametri chiave

### Impostazioni comuni per i 4 profili aggiornati/nuovi (`02`, `03_Placca`, `03_Knob`, `04`)
- **Adesione al piatto:** `Skirt` da **`3` linee** (`adhesion_type = skirt`, `skirt_line_count = 3`, `skirt_brim_speed = 20 mm/s`)
- **Primo layer pulito (anti-sbordo / piede d'elefante):** `layer_height_0 = 0.2 mm`, larghezza linea **`100%`** (`initial_layer_line_width_factor = 100`), flusso **`100%`** (`material_flow_layer_0 = 100`), compensazione piede d'elefante **`-0.10 mm`** (`xy_offset_layer_0 = -0.1`)
- **Velocità e dinamica estetica:** velocità stampa **`40 mm/s`** (`speed_print = 40`), pareti esterne **`20 mm/s`** (`speed_wall_0 = 20`), primo layer **`20 mm/s`** (`speed_layer_0 = 20`, `speed_print_layer_0 = 20`), accelerazione parete esterna **`500 mm/s²`** (`acceleration_enabled = True`, `acceleration_wall_0 = 500`), jerk parete esterna **`8 mm/s`** (`jerk_enabled = True`, `jerk_wall_0 = 8`)
- **Temperature e raffreddamento:** piatto **`60 °C`** costante; ugello **`210 °C`** sul primo layer → **`205 °C`** dal layer 2; ventola **`0%`** sul primo layer (`cool_fan_speed_0 = 0`) → **`100%`** dal **layer 4** (`cool_fan_full_layer = 4`)
- **Cucitura Z:** `sharpest_corner` con preferenza **Nascondi cucitura** (`z_seam_corner = z_seam_corner_inner`)

### Riepilogo dei 5 profili

| Profilo | Stato | Layer | Pareti | Infill | Supporti | Stiratura | Adesione | Parete est. |
| :--- | :--- | :---: | :---: | :---: | :--- | :---: | :--- | :---: |
| `DeskClock_01_Corpo1` | Invariato | `0.20 mm` | `3` | `20%` Gyroid | Albero (`buildplate`, Z `0.2 mm`, int. `55%`) | Off | Brim `7 mm` | `28 mm/s` |
| `DeskClock_02_Coperchio_e_Base` | Aggiornato | `0.16 mm` | `3` | `20%` Gyroid | Disattivati | Off | Skirt `3` linee | `20 mm/s` |
| `DeskClock_03_Placca_Display` | Nuovo | `0.12 mm` | `3` | `20%` Gyroid | Albero (`buildplate`, Z `0.2 mm`, int. `55%`) | On (tutti i top) | Skirt `3` linee | `20 mm/s` |
| `DeskClock_03_Knob` | Nuovo | `0.12 mm` | `3` | `20%` Gyroid | Disattivati (`slicing_tolerance = middle`) | On (tutti i top) | Skirt `3` linee | `20 mm/s` |
| `DeskClock_04_Diffusore_LED` | Aggiornato | `0.16 mm` | `10` | `0%` | Disattivati | Off | Skirt `3` linee | `20 mm/s` |
