# Escàner de ports TCP

## M1: escaneig seqüencial (`scanner_basic.c`)

El programa prova els ports d'un en un amb `connect`. Si retorna 0, el port és obert. Si falla amb `ECONNREFUSED`, és tancat, i amb `ETIMEDOUT` o `EHOSTUNREACH` el considerem filtrat. Qualsevol altre error, com `ENETUNREACH`, atura el programa amb un missatge. En acabar l'escaneig es mostren els rangs de ports oberts.

Escanejar `127.0.0.1 10000 11024` triga 0,008 s (mesurat amb `time`). El rang inclou els dos extrems, així que són 1025 ports.

## M2: timeout per port (`scanner_opt.c`)

Un port filtrat no respon, i `connect` es queda bloquejat fins que venç el timeout del sistema. Per evitar-ho posem un límit de 500 ms amb `setsockopt` i l'opció `SO_SNDTIMEO`. Quan salta, `connect` falla amb `EINPROGRESS` i comptem el port com a filtrat. Un port obert que trigui més de 500 ms a respondre també surt com a no obert.

| Prova | Temps |
|---|---|
| `127.0.0.1 10000 11024` | 0,007 s |
| `192.0.2.1 80 80` (1 port filtrat) | 0,50 s |
| `192.0.2.1 80 83` (4 ports filtrats) | 2,02 s |

A localhost no hi ha millora respecte de la M1 perquè cap port arriba al timeout. Amb ports filtrats el temps és de 0,5 s per port, de manera que 1024 ports trigarien uns 512 s.

## M3: concurrència (`scanner_con.c`)

Cada thread escaneja un tros consecutiu del rang. Si la divisió no és exacta, els primers threads fan un port més, i la diferència entre dos threads és com a molt d'un port. Tots escriuen al mateix array de resultats sense mutex, perquè cadascun només toca les seves posicions i el `main` no el llegeix fins que ha fet el `join` de tots.

### Temps mínim d'execució

Hem mesurat `scanner_con` amb `127.0.0.1 10000 11024` (1025 ports) en un i5-12500H, que té 12 nuclis i 16 CPUs lògiques. Cada valor és la mediana de 40 execucions.

| Threads | 1 | 2 | 4 | 8 | 16 | 32 | 64 | 256 | 1025 |
|---|---|---|---|---|---|---|---|---|---|
| Temps (ms) | 8,3 | 6,7 | 4,2 | 2,7 | 2,4 | 2,5 | 2,6 | 5,6 | 20,0 |

El temps mínim és d'uns 2,4 ms, amb 16 threads. Entre 16 i 64 les diferències són massa petites per ser significatives.

A localhost el kernel respon a cada `connect` immediatament, de manera que els threads gairebé no esperen i el temps depèn de la CPU. Com que la màquina només pot executar 16 threads alhora, afegir-ne més no augmenta el paral·lelisme. La millora amb 16 threads és de 3,5 vegades, lluny de 16, perquè cada thread escaneja uns 64 ports i el cost de crear-lo i esperar-lo ja és comparable a la feina que fa. Amb 1025 threads, un per port, aquest cost domina i el programa triga més que amb un de sol.

Amb ports filtrats el resultat canvia. Hem escanejat 1024 ports de `192.0.2.1`, una adreça que no respon, amb el timeout de 500 ms:

| Threads | 16 | 64 | 128 | 256 | 512 | 1024 |
|---|---|---|---|---|---|---|
| Temps (s) | 31,8 | 8,1 | 4,1 | 2,0 | 1,1 | 0,56 |

Un thread bloquejat al `connect` no gasta CPU, així que n'hi pot haver molts més que CPUs. El temps es redueix a la meitat cada vegada que dobles els threads, i segueix la fórmula `(ports / threads) · 0,5 s`. El mínim s'obté amb un thread per port i no pot baixar dels 0,5 s, que és el que triga a saltar el timeout.
