CFLAGS = -Wall -Wextra -pthread

all: scanner_basic scanner_opt scanner_con scanner_epoll

scanner_basic: scanner_basic.c
	gcc $(CFLAGS) scanner_basic.c -o scanner_basic

scanner_opt: scanner_opt.c
	gcc $(CFLAGS) scanner_opt.c -o scanner_opt

scanner_con: scanner_con.c
	gcc $(CFLAGS) scanner_con.c -o scanner_con

scanner_epoll: scanner_epoll.c
	gcc $(CFLAGS) scanner_epoll.c -o scanner_epoll

clean:
	rm -f scanner_basic scanner_opt scanner_con scanner_epoll
