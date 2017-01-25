#include <iostream>
#include <cstring>
#include <queue>
#include <sys/time.h>

#include "../src/Debug.h"
#include "../src/TCP.h"

using namespace std;

typedef pthread::AtomicCounter<int> Counter;

struct session: net::TCPSession {
    session(net::TCPSocket *socket, Counter &c):
        net::TCPSession(socket), counter(c) {
        ++counter;
        detach();
    }
    ~session() {
        sleep(100);
        --counter;
//        cout << __func__ << this << endl;
    }

    void run() {

        do {
            if (isPendingRead(100)) {
                char buf[100];
                ssize_t rv = readData(buf, sizeof(buf));

                if (rv <= 0)
                    return;

                if (writeData(buf, rv) != rv)
                    return;
            }
        } while (true);
    }

    Counter &counter;
};

int main(int argc, char **argv)
{
    Counter counter;

    if (argc < 2)
        return 0;

    try {
        net::TCPSocket socket(argv[1]);
        struct timeval time = {0,0};
        std::queue<struct timeval> timerconnectqueue;

        while (socket and socket.isPendingConnection()) {
            if (counter < 20) {
                cout << "accept" << endl;
                try {
                    new session(&socket, counter);
                }
                catch (int i) {
                    cout << i << ::strerror(i) << endl;
                }

                ::gettimeofday(&time, 0);
                timerconnectqueue.push(time);
                time.tv_sec -= 1;
                while (timercmp(&timerconnectqueue.front(), &time, <))
                    timerconnectqueue.pop();

                if (timerconnectqueue.size() > 10) {
                    timersub(&timerconnectqueue.back(),
                            &timerconnectqueue.front(),
                            &time);
                    pthread::Thread::sleep(
                            time.tv_sec * 1000 + time.tv_usec/1000);
                }
            }
            else {
                cout << "rejecting" << endl;
                socket.reject();
            }
        }
    }
    catch (std::string& s) {
        cout << s << endl;
        return 1;
    }


    return 0;
}


