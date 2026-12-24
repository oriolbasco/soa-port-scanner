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

## M4: epoll (`scanner_epoll.c`)

Un sol thread espera la resposta de tots els ports alhora. Primer llança un `connect` no bloquejant per port (`SOCK_NONBLOCK`), que torna immediatament amb `EINPROGRESS`, i registra cada socket a l'epoll amb `EPOLLOUT`. Després `epoll_wait` avisa a mesura que els `connect` acaben.

L'avís arriba tant si el port és obert com si és tancat, i per distingir-los consultem l'error del socket amb `getsockopt` i `SO_ERROR`: 0 vol dir obert i `ECONNREFUSED`, tancat. Els ports filtrats no generen cap avís. Quan passen 500 ms sense cap resposta nova, els que queden pendents es compten com a no oberts.

### Límit de fitxers oberts

El programa té un socket obert per port alhora. Amb el límit habitual de 1024 fitxers per procés pot escanejar 1020 ports com a màxim, i amb més acaba amb `socket: Too many open files`. Per escanejar el rang de l'enunciat cal apujar abans el límit al terminal:

```bash
ulimit -n 4096
time ./scanner_epoll 127.0.0.1 10000 11024
```

A la M3 passa el mateix amb 1024 threads i ports filtrats, perquè cada thread manté un socket obert.

### Comparació de les quatre versions

La columna de localhost és la mediana de 100 execucions amb `127.0.0.1 10000 11024` (1025 ports). La de ports filtrats correspon a 1024 ports de `192.0.2.1`.

| Versió | Localhost (ms) | 1024 ports filtrats |
|---|---|---|
| M1, seqüencial | 7,0 | no mesurat |
| M2, timeout | 7,9 | uns 512 s (calculat) |
| M3, 16 threads | 2,6 | 31,8 s |
| M3, 1024 threads | 20,0 (1025 threads) | 0,56 s |
| M4, epoll | 10,3 | 0,51 s |

A localhost la M4 és la més lenta de les versions d'un sol thread. Els ports responen immediatament, no hi ha cap espera per aprofitar, i cada port necessita dues crides al sistema més que a la M1 (`epoll_ctl` i `getsockopt`). La M3 amb 16 threads guanya perquè reparteix aquesta feina entre diverses CPUs.

Amb ports filtrats gairebé tot el temps és espera. La M4 espera tots els ports alhora i triga poc més dels 500 ms del timeout, una mica menys que la M3 amb 1024 threads i sense haver-los de crear.
