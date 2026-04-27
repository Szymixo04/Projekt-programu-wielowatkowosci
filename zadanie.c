#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <pthread.h>
#include <unistd.h>

struct wektor {
    unsigned short cechy[3];
    unsigned short etykieta;
};

struct wektor *g_datatrain = NULL;
struct wektor *g_datatest = NULL;
int g_trainlicz = 0;
int g_testlicz = 0;

double euklides(struct wektor v1, struct wektor v2) {
    double suma = 0.0;
    double e = (double)v1.cechy[0] - (double)v2.cechy[0];
    double a = (double)v1.cechy[1] - (double)v2.cechy[1];
    double s = (double)v1.cechy[2] - (double)v2.cechy[2];
    suma = (e * e) + (a * a) + (s * s);
    return sqrt(suma);
}

int liczlinie(const char *nazwapliku) {
    FILE *p = fopen(nazwapliku, "r");
    if (!p) return 1;
    int licz = 0;
    char linia[128];
    while (fgets(linia, sizeof(linia), p)) {
        licz++;
    }
    fclose(p);
    return licz - 1;
}

void ladujplik(const char *nazwapliku, struct wektor *dane, int licz) {
    FILE *p = fopen(nazwapliku, "r");
    char linia[128];
    fgets(linia, sizeof(linia), p);
    for (int i = 0; i < licz; i++) {
        fscanf(p, "%hu,%hu,%hu,%hu",
            &dane[i].cechy[0],
            &dane[i].cechy[1],
            &dane[i].cechy[2],
            &dane[i].etykieta);
    }
    fclose(p);
}

pthread_mutex_t g_mutex;
int g_hit = 0;
int g_miss = 0;
int g_przetworzone = 0;
int g_watek_dziala = 0;
int g_wstrzymany = 0;

#define LICZBA_WATKOW 4
int g_watki_zakonczone = 0;
int g_watki_uruchomione = 0;

struct WatekDane {
    int id;
    int poczatek;
    int koniec;
};
struct WatekDane g_dane_watkow[LICZBA_WATKOW];

void *klasyfikacja(void *arg) {
    struct WatekDane *dane = (struct WatekDane *)arg;
    int poczatek = dane->poczatek;
    int koniec = dane->koniec;
    int i = poczatek;

    while (g_watek_dziala == 1) {
        pthread_mutex_lock(&g_mutex);
        while (g_wstrzymany == 1 && g_watek_dziala == 1) {
            pthread_mutex_unlock(&g_mutex);
            usleep(100000);
            pthread_mutex_lock(&g_mutex);
        }
        if (i >= koniec || g_watek_dziala == 0) {
            if (i >= koniec) {
                g_watki_zakonczone++;
                if (g_watki_zakonczone == LICZBA_WATKOW) {
                    g_watek_dziala = 0;
                }
            }
            pthread_mutex_unlock(&g_mutex);
            break;
        }
        pthread_mutex_unlock(&g_mutex);
        double min_od1 = 999999999.0;
        int naj_indeks = 0;
        for (int j = 0; j < g_trainlicz; j++) {
            double od1 = euklides(g_datatest[i], g_datatrain[j]);
            if (od1 < min_od1) {
                min_od1 = od1;
                naj_indeks = j;
            }
        }
        pthread_mutex_lock(&g_mutex);
        if (g_watek_dziala == 0) {
            pthread_mutex_unlock(&g_mutex);
            break;
        }
        if (g_datatest[i].etykieta == g_datatrain[naj_indeks].etykieta) {
            g_hit++;
        } else {
            g_miss++;
        }
        g_przetworzone++;
        i++;
        pthread_mutex_unlock(&g_mutex);
    }

    return NULL;
}

int main() {
    pthread_mutex_init(&g_mutex, NULL);
    g_trainlicz = liczlinie("train.csv");
    g_testlicz = liczlinie("test.csv");
    g_datatrain = (struct wektor*)malloc(g_trainlicz * sizeof(struct wektor));
    g_datatest = (struct wektor*)malloc(g_testlicz * sizeof(struct wektor));
    ladujplik("train.csv", g_datatrain, g_trainlicz);
    ladujplik("test.csv", g_datatest, g_testlicz);
    
    pthread_t watki[LICZBA_WATKOW];
    char wybor = ' ';
    while (1) {
        printf("[K] Klasyfikuj, [W] Wstrzymaj/Wznow, [R] Restart, [P] Pokaz postep, [Z] Zakoncz\n");
        wybor = getchar();
        while (getchar() != '\n');
        
        if (wybor == 'K' || wybor == 'k') {
            pthread_mutex_lock(&g_mutex);
            if (g_watek_dziala == 0) {
                if (g_watki_uruchomione == 1) {
                    pthread_mutex_unlock(&g_mutex);
                    for (int w = 0; w < LICZBA_WATKOW; w++) {
                        pthread_join(watki[w], NULL);
                    }
                    pthread_mutex_lock(&g_mutex);
                }
                g_hit = 0;
                g_miss = 0;
                g_przetworzone = 0;
                g_watek_dziala = 1;
                g_wstrzymany = 0;
                g_watki_zakonczone = 0;
                g_watki_uruchomione = 1;
                
                int porcja = g_testlicz / LICZBA_WATKOW;
                int reszta = g_testlicz % LICZBA_WATKOW;
                int aktualny_poczatek = 0;
                
                for (int w = 0; w < LICZBA_WATKOW; w++) {
                    g_dane_watkow[w].id = w;
                    g_dane_watkow[w].poczatek = aktualny_poczatek;
                    g_dane_watkow[w].koniec = aktualny_poczatek + porcja + (w < reszta ? 1 : 0);
                    aktualny_poczatek = g_dane_watkow[w].koniec;
                }
                pthread_mutex_unlock(&g_mutex);
                printf("Uruchomienie klasyfikacji\n");
                for (int w = 0; w < LICZBA_WATKOW; w++) {
                    int result = pthread_create(&watki[w], NULL, klasyfikacja, &g_dane_watkow[w]);
                    if (result != 0) {
                        printf("Blad przy tworzeniu watku: %d\n", result);
                    }
                }
            } else {
                pthread_mutex_unlock(&g_mutex);
                printf("Klasyfikacja trwa.\n");
            }
        }
        
        if (wybor == 'W' || wybor == 'w') {
            pthread_mutex_lock(&g_mutex);
            if (g_watek_dziala == 1) {
                if (g_wstrzymany == 0) {
                    g_wstrzymany = 1;
                    printf("Obliczenia wstrzymane.\n");
                } else {
                    g_wstrzymany = 0;
                    printf("Obliczenia wznowione.\n");
                }
            } else {
                printf("Brak aktywnych obliczen.\n");
            }
            pthread_mutex_unlock(&g_mutex);
        }
        
        if (wybor == 'R' || wybor == 'r') {
            pthread_mutex_lock(&g_mutex);
            if (g_watek_dziala == 1) {
                g_watek_dziala = 0;
                pthread_mutex_unlock(&g_mutex);
                for (int w = 0; w < LICZBA_WATKOW; w++) {
                    pthread_join(watki[w], NULL);
                }
                
                pthread_mutex_lock(&g_mutex);
                g_hit = 0;
                g_miss = 0;
                g_przetworzone = 0;
                g_watek_dziala = 1;
                g_wstrzymany = 0;
                g_watki_zakonczone = 0;
                g_watki_uruchomione = 1;
                pthread_mutex_unlock(&g_mutex);
                
                for (int w = 0; w < LICZBA_WATKOW; w++) {
                    int result = pthread_create(&watki[w], NULL, klasyfikacja, &g_dane_watkow[w]);
                    if (result != 0) {
                        printf("Blad przy tworzeniu watku: %d\n", result);
                    }
                }
                printf("Restart obliczen.\n");
            } else {
                printf("Brak obliczen do zrestartowania.\n");
                pthread_mutex_unlock(&g_mutex);
            }
        }
        
        if (wybor == 'P' || wybor == 'p') {
            pthread_mutex_lock(&g_mutex);
            int h = g_hit;
            int m = g_miss;
            int p = g_przetworzone;
            int dziala = g_watek_dziala;
            int wstrzymany = g_wstrzymany;
            pthread_mutex_unlock(&g_mutex);
            
            double procent = 0.0;
            if (g_testlicz > 0) {
                procent = ((double)p / (double)g_testlicz) * 100.0;
            }
            printf("Hit = %d\nMiss = %d\nPostep: %.2f%%\n", h, m, procent);
            printf("Stan: ");
            if (dziala == 0) {
                if (p == 0) {
                    printf("Bezczynny\n");
                } else {
                    printf("Zakonczony\n");
                }
            } else {
                if (wstrzymany == 1) {
                    printf("Wstrzymany\n");
                } else {
                    printf("Uruchomiony\n");
                }
            }
        }
        if (wybor == 'Z' || wybor == 'z') {
            printf("Koniec programu.\n");
            double dokladnosc = 0.0;
            if (g_hit + g_miss > 0)
                dokladnosc = 100.0 * g_hit / (g_hit + g_miss);
            	printf("Dokladnosc: %.2f %%\n", dokladnosc);
            break;
        }
    }
    pthread_mutex_lock(&g_mutex);
    if (g_watki_uruchomione == 1) {
        g_watek_dziala = 0;
        pthread_mutex_unlock(&g_mutex);
        for (int w = 0; w < LICZBA_WATKOW; w++) {
            pthread_join(watki[w], NULL);
        }
    } else {
        pthread_mutex_unlock(&g_mutex);
    }
    return 0;
}
