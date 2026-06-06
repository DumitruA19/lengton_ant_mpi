# Simularea automatului celular Furnica lui Langton în 2D folosind MPI

## 1. Descriere generală

Acest proiect implementează simularea automatului celular **Furnica lui Langton** în spațiu bidimensional, folosind atât o variantă secvențială, cât și o variantă paralelizată prin **MPI**.

Furnica lui Langton este un automat celular definit pe o grilă bidimensională de celule albe și negre. Pe această grilă se deplasează una sau mai multe furnici, fiecare având o poziție și o direcție de deplasare.

Regula de tranziție este următoarea:

- dacă furnica se află pe o celulă albă:
  - se rotește cu 90° la dreapta;
  - inversează culoarea celulei;
  - avansează un pas;

- dacă furnica se află pe o celulă neagră:
  - se rotește cu 90° la stânga;
  - inversează culoarea celulei;
  - avansează un pas.

Grila este tratată toroidal, adică atunci când o furnică iese printr-o margine, reapare prin marginea opusă.

Proiectul include și o extensie multi-agent, în care mai multe furnici se deplasează simultan pe aceeași grilă. Pentru această situație au fost implementate mecanisme de tratare a conflictelor atunci când mai multe furnici încearcă să modifice aceeași celulă.

---

## 2. Funcționalități implementate

Proiectul conține următoarele funcționalități:

- simularea Furnicii lui Langton în 2D;
- suport pentru una sau mai multe furnici;
- variantă secvențială;
- variantă paralelă folosind MPI;
- partiționarea domeniului pe rânduri;
- comunicare ghost rows cu `MPI_Sendrecv`;
- distribuirea grilei inițiale cu `MPI_Scatterv`;
- colectarea grilei finale cu `MPI_Gatherv`;
- migrarea furnicilor între procese;
- serializarea furnicilor pentru comunicare între procese;
- rezolvarea conflictelor prin prioritate deterministă după ID-ul furnicii;
- generarea de imagini `.ppm` pentru vizualizarea rezultatului;
- generarea periodică de frame-uri pentru animație;
- benchmark pentru 1, 2 și 4 procese;
- calculul speedup-ului și al eficienței.

---

## 3. Structura proiectului

Structura proiectului este următoarea:

```text
langton_ant_mpi/
├── src/
│   ├── langton_seq.c
│   └── langton_mpi.c
├── results/
│   ├── benchmark.csv
│   ├── benchmark_final.csv
│   ├── benchmark_full.csv
│   └── fisiere .ppm generate
├── report/
├── Makefile
├── benchmark.sh
├── benchmark_full.sh
└── README.md
```

Descrierea fișierelor principale:

* `src/langton_seq.c` — implementarea secvențială a simulării;
* `src/langton_mpi.c` — implementarea paralelă folosind MPI;
* `Makefile` — automatizează compilarea proiectului;
* `benchmark_full.sh` — rulează benchmark-ul complet;
* `results/benchmark_full.csv` — conține rezultatele experimentale;
* `results/*.ppm` — imagini generate în urma simulării.

---

## 4. Cerințe software

Proiectul a fost testat pe Linux / WSL Ubuntu.

Sunt necesare următoarele pachete:

* GCC;
* OpenMPI;
* Make;
* Bash.

Instalare pe Ubuntu / WSL:

```bash
sudo apt update
sudo apt install -y build-essential openmpi-bin libopenmpi-dev make
```

Verificare instalare:

```bash
gcc --version
mpicc --version
mpirun --version
make --version
```

---

## 5. Compilare

Compilarea proiectului se face din directorul principal:

```bash
make clean
make
```

După compilare se generează două executabile:

```text
langton_seq
langton_mpi
```

Pentru ștergerea executabilelor și a fișierelor `.ppm` generate:

```bash
make clean
```

---

## 6. Rulare variantă secvențială

Exemplu de rulare secvențială:

```bash
./langton_seq -n 500 -t 10000 -ants 100 -o results/seq_full_100ants.ppm
```

Parametri disponibili:

```text
-n       dimensiunea grilei N x N
-t       numărul de pași ai simulării
-ants    numărul de furnici
-o       fișierul de ieșire .ppm
-gather  frecvența de generare a frame-urilor intermediare
```

Exemplu cu o singură furnică:

```bash
./langton_seq -n 500 -t 10000 -ants 1 -o results/seq_full_1ant.ppm
```

Exemplu cu 100 furnici:

```bash
./langton_seq -n 500 -t 10000 -ants 100 -o results/seq_full_100ants.ppm
```

---

## 7. Rulare variantă MPI

Exemplu de rulare cu 4 procese:

```bash
mpirun -np 4 ./langton_mpi -n 500 -t 10000 -ants 100 -o results/mpi_full_100ants.ppm
```

Dacă mediul are mai puține sloturi disponibile, se poate folosi:

```bash
mpirun --oversubscribe -np 4 ./langton_mpi -n 500 -t 10000 -ants 100 -o results/mpi_full_100ants.ppm
```

Exemplu cu o singură furnică:

```bash
mpirun -np 4 ./langton_mpi -n 500 -t 10000 -ants 1 -o results/mpi_full_1ant.ppm
```

Exemplu cu 100 furnici:

```bash
mpirun -np 4 ./langton_mpi -n 500 -t 10000 -ants 100 -o results/mpi_full_100ants.ppm
```

---

## 8. Generare frame-uri pentru animație

Programul permite colectarea periodică a grilei și generarea de frame-uri `.ppm`.

Exemplu:

```bash
mpirun -np 4 ./langton_mpi -n 300 -t 5000 -ants 50 -o results/anim_mpi.ppm -gather 1000
```

Această comandă generează fișiere de forma:

```text
results/anim_mpi.ppm_step_00001000.ppm
results/anim_mpi.ppm_step_00002000.ppm
results/anim_mpi.ppm_step_00003000.ppm
results/anim_mpi.ppm_step_00004000.ppm
results/anim_mpi.ppm_step_00005000.ppm
results/anim_mpi.ppm
```

---

## 9. Verificarea corectitudinii

Pentru verificarea corectitudinii, se compară rezultatul secvențial cu rezultatul MPI.

Exemplu pentru o singură furnică:

```bash
./langton_seq -n 500 -t 10000 -ants 1 -o results/seq_full_1ant.ppm
mpirun -np 4 ./langton_mpi -n 500 -t 10000 -ants 1 -o results/mpi_full_1ant.ppm
```

Verificare fișiere:

```bash
cmp -s results/seq_full_1ant.ppm results/mpi_full_1ant.ppm && echo "OK: output identic" || echo "Diferente"
```

Exemplu pentru 100 furnici:

```bash
./langton_seq -n 500 -t 10000 -ants 100 -o results/seq_full_100ants.ppm
mpirun -np 4 ./langton_mpi -n 500 -t 10000 -ants 100 -o results/mpi_full_100ants.ppm
```

Verificare:

```bash
cmp -s results/seq_full_100ants.ppm results/mpi_full_100ants.ppm && echo "OK: output identic pentru 100 furnici" || echo "Diferente"
```

În testele efectuate, rezultatele secvențiale și cele MPI au produs același număr de celule negre și același număr de conflicte, validând corectitudinea implementării paralele.

---

## 10. Strategie de paralelizare

Paralelizarea a fost realizată folosind o partiționare 1D pe rânduri.

Pentru o grilă de dimensiune `N x N` și `P` procese MPI, fiecare proces primește un subset de rânduri. Dacă `N` nu se împarte exact la `P`, primele procese primesc câte un rând suplimentar.

Fiecare proces gestionează:

* zona locală a grilei;
* furnicile aflate în domeniul său;
* două ghost rows:

  * rând fantomă superior;
  * rând fantomă inferior.

Comunicarea ghost rows se face cu:

```c
MPI_Sendrecv
```

Această comunicare permite proceselor vecine să schimbe informații despre rândurile de frontieră.

---

## 11. Migrarea furnicilor între procese

Atunci când o furnică trece din domeniul unui proces în domeniul altui proces, ea trebuie migrată.

Implementarea folosește:

* cozi locale de trimitere pentru furnicile care ies în sus;
* cozi locale de trimitere pentru furnicile care ies în jos;
* serializarea furnicilor în vectori de întregi;
* comunicare între procese vecine;
* adăugarea furnicilor primite în lista locală a procesului destinatar.

Fiecare furnică este reprezentată prin:

```c
typedef struct {
    int id;
    int row;
    int col;
    int dir;
} Ant;
```

Câmpurile au următorul rol:

* `id` — identificator unic;
* `row` — rândul curent;
* `col` — coloana curentă;
* `dir` — direcția curentă.

Direcțiile sunt codificate astfel:

```text
0 = sus
1 = dreapta
2 = jos
3 = stânga
```

---

## 12. Rezolvarea conflictelor

În varianta multi-furnică pot apărea conflicte atunci când două sau mai multe furnici încearcă să modifice aceeași celulă în același pas de simulare.

Pentru a evita rezultate nedeterministe, s-a folosit o strategie deterministă:

* furnicile sunt sortate după ID;
* prima furnică ce ajunge la celulă o modifică;
* celelalte furnici detectate pe aceeași celulă sunt contabilizate ca situații conflictuale;
* numărul conflictelor este raportat la final.

Această strategie permite reproducerea acelorași rezultate în varianta secvențială și în varianta MPI.

---

## 13. Benchmark

Benchmark-ul complet se rulează cu:

```bash
./benchmark_full.sh
```

Rezultatele sunt salvate în:

```text
results/benchmark_full.csv
```

Pentru afișare în terminal:

```bash
column -s, -t results/benchmark_full.csv
```

---

## 14. Rezultate experimentale

Rezultatele obținute în testele efectuate au fost:

```text
implementare  N     pasi    furnici  procese  timp_secunde  celule_negre  conflicte  migrari  speedup  eficienta_procente
Secvential    500   100000  100      1        0.220344      124656        3804       0        1.0000   100.00
MPI           500   100000  100      1        0.279219      124656        3804       0        0.7891   78.91
MPI           500   100000  100      2        0.286939      124656        3804       20080    0.7679   38.40
MPI           500   100000  100      4        0.288291      124656        3804       39558    0.7643   19.11
Secvential    1000  100000  500      1        1.569276      499904        28510      0        1.0000   100.00
MPI           1000  100000  500      1        2.044154      499904        28510      0        0.7677   76.77
MPI           1000  100000  500      2        1.183105      499904        28510      50866    1.3264   66.32
MPI           1000  100000  500      4        0.679376      499904        28510      100286   2.3099   57.75
```

---

## 15. Interpretarea rezultatelor

Pentru cazul `N=500`, `100.000` pași și `100` furnici, versiunea MPI nu obține speedup pozitiv. Explicația este că problema este prea mică pentru ca paralelizarea să compenseze costul comunicării. În acest caz, overhead-ul produs de comunicarea ghost rows, migrarea furnicilor și sincronizarea dintre procese este mai mare decât câștigul obținut prin împărțirea grilei.

Pentru cazul `N=1000`, `100.000` pași și `500` furnici, versiunea MPI obține accelerare reală. Cu 2 procese se obține un speedup de `1.3264`, iar cu 4 procese se obține un speedup de `2.3099`. Eficiența pentru 4 procese este de `57.75%`.

Acest rezultat arată că paralelizarea devine utilă pentru scenarii mai mari, în care există mai mult calcul local și mai multe furnici distribuite pe domenii diferite. În aceste condiții, costul comunicării este compensat de împărțirea volumului de lucru.

---

## 16. Metrici utilizate

Speedup-ul a fost calculat cu formula:

```text
S(p) = T1 / Tp
```

unde:

* `T1` este timpul versiunii secvențiale;
* `Tp` este timpul versiunii MPI cu `p` procese.

Eficiența a fost calculată cu formula:

```text
E(p) = S(p) / p * 100
```

unde:

* `S(p)` este speedup-ul;
* `p` este numărul de procese MPI.

---

## 17. Observații despre performanță

Rezultatele confirmă un principiu important al programării paralele: paralelizarea nu garantează automat creșterea performanței.

Performanța depinde de raportul dintre:

* cantitatea de calcul local;
* costul comunicării;
* numărul de procese;
* frecvența migrării agenților;
* dimensiunea problemei;
* numărul de furnici.

Pentru probleme mici, overhead-ul MPI poate domina timpul total. Pentru probleme mai mari, MPI poate aduce speedup real.

---

## 18. Exemple de comenzi utile

Compilare:

```bash
make clean
make
```

Rulare secvențială simplă:

```bash
./langton_seq -n 500 -t 10000 -ants 1 -o results/seq_1ant.ppm
```

Rulare MPI cu 4 procese:

```bash
mpirun -np 4 ./langton_mpi -n 500 -t 10000 -ants 1 -o results/mpi_1ant.ppm
```

Rulare multi-furnică:

```bash
mpirun -np 4 ./langton_mpi -n 500 -t 10000 -ants 100 -o results/mpi_100ants.ppm
```

Rulare cu frame-uri:

```bash
mpirun -np 4 ./langton_mpi -n 300 -t 5000 -ants 50 -o results/anim_mpi.ppm -gather 1000
```

Benchmark:

```bash
./benchmark_full.sh
```

Vizualizare benchmark:

```bash
column -s, -t results/benchmark_full.csv
```

---

## 19. Concluzie

Proiectul demonstrează implementarea unui automat celular de tip Furnica lui Langton în 2D, atât în variantă secvențială, cât și în variantă paralelă folosind MPI.

Implementarea MPI include principalele concepte ale programării distribuite:

* partiționarea domeniului;
* comunicarea între procese;
* ghost rows;
* migrarea agenților;
* tratarea conflictelor;
* colectarea rezultatelor;
* evaluarea performanței.

Rezultatele experimentale arată că pentru probleme mici MPI poate fi mai lent decât varianta secvențială, din cauza overhead-ului de comunicare. Pentru probleme mai mari, cu mai multe furnici, versiunea MPI obține speedup real, demonstrând utilitatea paralelizării.

---

## 20. Interfata web si backend Node.js

Au fost adaugate doua foldere noi:

```text
server/   backend Express care ruleaza executabilele existente
web/      frontend React + Vite pentru configurare, rulare si vizualizare PPM
```

### Compilare proiect C/MPI inainte de demo

Din directorul principal:

```bash
make clean
make
```

Executabilele necesare pentru backend sunt:

```text
./langton_seq
./langton_mpi
```

### Instalare si pornire backend

```bash
cd server
npm install
npm run dev
```

Backendul porneste implicit pe:

```text
http://localhost:3001
```

Endpointuri disponibile:

```text
POST /api/run
GET  /api/ppm?file=ui_seq.ppm
GET  /api/ppm?file=ui_mpi.ppm
```

Exemplu body pentru rulare:

```json
{
  "implementation": "mpi",
  "n": 500,
  "steps": 10000,
  "ants": 100,
  "processes": 4,
  "gatherEvery": 0
}
```

### Instalare si pornire frontend

```bash
cd web
npm install
npm run dev
```

Frontendul porneste implicit pe:

```text
http://localhost:5173
```

### Ce face UI-ul

Interfata permite:

* alegerea implementarii secventiale sau MPI;
* configurarea parametrilor `N`, pasi, furnici, procese si `gatherEvery`;
* rularea simularii din browser;
* afisarea metricilor returnate de executabil;
* calcul si afisare speedup atunci cand exista un timp secvential de referinta;
* randarea fisierului `.ppm` P3 pe un `canvas`.

### Observatii

* backendul creeaza automat folderul `results/` daca lipseste;
* inputurile sunt validate strict pentru a evita command injection;
* pentru varianta MPI se foloseste `child_process.spawn`, nu `exec`;
* algoritmul C existent nu a fost rescris.

---

## 21. Animatie si export video

Pentru animatie, seteaza `gatherEvery > 0`. Backendul va crea automat un folder unic:

```text
results/runs/<runId>/
```

In acest folder se salveaza:

```text
frame.ppm
frame.ppm_step_00000050.ppm
frame.ppm_step_00000100.ppm
...
```

Pentru varianta secventiala se genereaza si frame-uri cu overlay pentru furnici:

```text
frame_ants.ppm
frame_ants.ppm_step_00000050.ppm
...
```

### Valori recomandate pentru demo

```text
N = 300
pasi = 5000
furnici = 20
gatherEvery = 50 sau 100
FPS = 10
```

### Cum rulez animatia

1. Compilezi proiectul C/MPI:

```bash
make clean
make
```

2. Pornesti backendul:

```bash
cd server
npm install
npm run dev
```

3. Pornesti frontendul:

```bash
cd web
npm install
npm run dev
```

4. In UI setezi `gatherEvery` la o valoare mai mare decat `0`, rulezi simularea si folosesti sectiunea `Animatie / Video`.

### Export video

Butonul `Exporta video WebM` foloseste `canvas.captureStream(fps)` si `MediaRecorder` pentru a salva animatia ca:

```text
langton_ant_animation_<runId>.webm
```

Fisierul `.webm` poate fi deschis direct in browser sau convertit ulterior in `.mp4` cu un utilitar extern, de exemplu `ffmpeg`.

### Nota MPI

In varianta MPI, frame-urile intermediare sunt generate momentan doar cu grila alb/negru. In cod exista un `TODO` clar pentru colectarea globala a furnicilor si desenarea overlay-ului rosu si in varianta paralela.
