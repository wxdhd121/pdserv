/*****************************************************************************
 *
 *  Copyright 2021 Bjarne von Horn (vh at igh dot de)
 *
 *  This file is part of the pdserv library.
 *
 *  The pdserv library is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU Lesser General Public License as published
 *  by the Free Software Foundation, either version 3 of the License, or (at
 *  your option) any later version.
 *
 *  The pdserv library is distributed in the hope that it will be useful, but
 *  WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY
 *  or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU Lesser General Public
 *  License for more details.
 *
 *  You should have received a copy of the GNU Lesser General Public License
 *  along with the pdserv library. If not, see <http://www.gnu.org/licenses/>.
 *
 *****************************************************************************/

#include <pdserv.h>

#include <signal.h>
#include <time.h>
#include <unistd.h>

#include <atomic>
#include <iostream>
#include <memory>
#include <stdexcept>

static std::atomic_bool running{true};

struct PdServDeleter
{
    void operator()(pdserv * serv)
    {
        if (serv)
            pdserv_exit(serv);
    }
};

using PdServHandle = std::unique_ptr<pdserv, PdServDeleter>;

class MyMain
{
    PdServHandle serv;
    pdtask * task1, *task2;
    char var1 = 'a';
    double var2 = 0;
public:

    static constexpr int decimation_wrap{10};
    static constexpr double task1_tsample{0.01};
    static constexpr double task2_tsample{task1_tsample * decimation_wrap};
    MyMain();
    void execute();
};

int main()
{
    signal(SIGINT, [](int) { running = false; });
    MyMain m;
    m.execute();
}


MyMain::MyMain() :
    serv(pdserv_create("MyServer", "1.0",[](timespec *t) { return clock_gettime(CLOCK_REALTIME, t); } )),
    task1(pdserv_create_task(serv.get(), task1_tsample, "Task 1")),
    task2(pdserv_create_task(serv.get(), task2_tsample, "Task 2"))
{
    pdserv_signal(task1, 1, "/signal1", pd_char_T, &var1, 1, nullptr);
    pdserv_signal(task2, 1, "/signal2", pd_double_T, &var2, 1, nullptr);
    if (pdserv_prepare(serv.get()) != 0)
        throw std::runtime_error("prepare() failed");
}

void MyMain::execute()
{
    int decimation_counter = 0;
    timespec current_time;
    while(running)
    {
        clock_gettime(CLOCK_REALTIME, &current_time);
        if (var1 == 'z')
        {
            var1 = 'a';
            var2 = 0;
        }
        else
            ++var1;

        pdserv_update(task1, &current_time);

        if (decimation_counter == decimation_wrap)
        {
            std::cout << "\rVar1: " << var1 << ", var2: " << var2 << std::flush;
            decimation_counter = 0;
            var2 += var1;
            var2 /= (var1 - 'a');
            pdserv_update(task2, &current_time);
        } else {
            ++decimation_counter;
        }

        usleep(1000 * 10);
    }
}
