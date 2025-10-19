#include <iostream>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <string.h>
#include <signal.h>
#include <wait.h>
void handle_error(const char *str){
    // std::cout<<str<<std::endl;
    fputs(str,stderr);
    exit(-1);
}
void CreateClient(int argv,char *args[]){
    if (argv != 3){
        fputs("Usage is main <ip> <port>",stdout);
        handle_error("argv error!\n");
    }
    int sock_client;
    sock_client = socket(PF_INET,SOCK_STREAM,0);

    if (sock_client == -1)handle_error("socket_client failed!\n");
    struct sockaddr_in server{};//聚合初始化，等价于先struct sockaddr_in server;memset(&server,0,sizeof(server));将server结构体里面的所有字节都初始化为0
    //聚会初始化要满足如下所有条件：
    // 1.没有用户定义的构造函数
    // 2.没有私有（private）或受保护（protected）的非静态成员
    // 3.没有虚函数
    // 4.没有虚基类
    // 5.没有继承别的类
    socklen_t server_len = sizeof(server);
    server.sin_family=AF_INET;
    server.sin_addr.s_addr=inet_addr(args[1]);
    // server.sin_addr.s_addr=inet_addr("127.0.0.1");
    server.sin_port=htons(atoi(args[2]));
    char buffer[512]="hello server";
    int ret = connect(sock_client,(struct sockaddr*)&server,server_len);
    if (ret == -1)handle_error("connect failed!\n");

    int sent = 0;
    int total = strlen(buffer) + 1;//把最后的'\0'也发送出去，当作服务端read的结束标志符
    while (sent < total){
        int ret = write(sock_client,buffer+sent,total-sent);
        if (ret == -1){
            if (errno==EINTR)continue;
            handle_error("write_client failed!\n");
        }
        sent += ret;
    }
    memset(buffer,0,sizeof(buffer));
    // int len = read(sock_client,buffer,sizeof(buffer));
    // if (len <= 0)handle_error("read_server failed!\n");
    // buffer[len]='\0';
    total = 0;//当前read到的字节数
    while (true){
        ssize_t len =read(sock_client,buffer+total,sizeof(buffer)-total);
        if (len < 0){
            if (errno==EINTR)continue;
            handle_error("read_client failed!\n");
        }
        if (len==0)break;//防止无限等待，读不到数据就退出循环
        total+=len;
        if (memchr(buffer,'\0',total)!=nullptr)break;
        if (total>=sizeof(buffer))handle_error("message to long!\n");
    }
    std::cout<<"Echo:"<<buffer<<std::endl;

    // std::cout<<123<<std::endl;
}
void CloseZProcess(int sig){
    int status=0;
    pid_t pid;
    // wait(&status);
    while ((pid = waitpid(-1,&status,WNOHANG))>0)std::cout<<pid<<"Process is reap!\n"<<std::endl;
    //这一行while讲一下，-1表示回收任意已经结束的进程，status获取结束状态码，WNOHANG和0的区别：如果是0那handler的进程就卡在这里了，直到有一个子进程需要回收
    //而WNOHANG当没有子进程需要回收的时候就不会阻塞在这里，而是直接返回0
    //为什么要用while：因为一次SIGCHLD可能代表多个子进程结束，也就是说可能有多个子进程几乎同时结束，但此时只会触发一次handler，所以这里需要使用while将所有结束的子进程都回收掉
}
void CreateServer(int argv,char *args[]){
    //这端代码写在CreateServer里面，只会回收在这个函数里面创建的子进程
    //而服务器一般都要长期运行，客户端都非常短命，所以服务器必须得回收僵尸进程，而客户端不用(一般用户用完之后就关闭客户端了，所有进程都杀死了)
    struct sigaction sa{};
    sa.sa_handler = CloseZProcess;//指定信号处理函数，当接收到某一信号(下面会设置具体那些信号),内核会回调CloseZProcess函数，这个函数必须是返回void，一个形参int
    sigemptyset(&sa.sa_mask);//将sa的信号屏蔽集制空
    //讲一下信号屏蔽：
    //我们之前的基础都知道，我们设置一个信号，比如alarm(2)那是不是在2秒后，主进程会阻塞，内核去执行alarm指向的回调函数handler
    //那如果我们再执行handler的时候，又来了一个信号呢？这个时候信号屏蔽集就派上用场了，我们可以在sa.sa_make里面设置我们想屏蔽的信号
    //这个时候如果来的是屏蔽集里面的信号，会等handler执行结束再进行处理，如果这个信号不在屏蔽集里面，那么会打断当前的handler转而去执行
    //这个信号该执行的handler，等这个信号的handler执行完毕再回来接着执行当前handler

    sa.sa_flags = SA_RESTART;//自动重启accept/read/write，也就是说当返回的ret==-1并且errno==EINTR的时候由内核自动重启该系统调用
    //而不用我们到处写if(errno==EINTR)continue;

    if (sigaction(SIGCHLD,&sa,nullptr) < 0){//把 SIGCHLD 信号的处理方式，设置为结构体 sa 中指定的处理方案。如果设置失败就返回-1
        //这里会自动把SIGCHLD加入sa的信号屏蔽集！
        handle_error("sigaction failed!\n");
    }
    if (argv != 3){
        fputs("Usage is main <ip> <port>",stdout);
        handle_error("argv error!\n");
    }
    int sock_server,sock_client;
    sock_server = socket(PF_INET,SOCK_STREAM,0);
    if (sock_server == -1)handle_error("socket_server failed!\n");
    struct sockaddr_in server,client;
    socklen_t server_len = sizeof(server),client_len = sizeof(client);
    server.sin_family=AF_INET;
    server.sin_addr.s_addr=inet_addr(args[1]);
    server.sin_port=htons(atoi(args[2]));
    int opt = 1;
    setsockopt(sock_server,SOL_SOCKET,SO_REUSEADDR,(void *)&opt,sizeof(opt));//解决因为time-wait出现的bind failed
    int ret = bind(sock_server,(struct sockaddr*)&server,server_len);
    if (ret == -1)handle_error("bind failed!\n");
    ret = listen(sock_server,5);
    if (ret == -1)handle_error("listen failed!\n");
    while (true)
    {
        while (true){
            client_len = sizeof(client);//兼容IPV6等其他协议,sizeof(client)值不一样
            sock_client = accept(sock_server,(struct sockaddr*)&client,&client_len);
            if (sock_client>=0)break;
            if (errno==EINTR)continue;
            handle_error("accept failed!\n");
        }
        pid_t pid = fork();
        if (pid == 0)//子进程用来出来客户端信息
        {
            char buffer[512];
            // int len = read(sock_client,buffer,sizeof(buffer));
            // if (len <= 0)handle_error("read_client failed!\n");
            // buffer[len]='\0';
            int total = 0;//目前读取到的字节数
            while (true){
                ssize_t len = read(sock_client,buffer+total,sizeof(buffer)-total);
                if (len < 0){
                    if (errno==EINTR)continue;
                    handle_error("read failed!\n");
                }
                total+=len;
                if (len==0)break;//防止无限等待，读不到数据就退出循环
                if (memchr(buffer,'\0',total) != nullptr)break;//目前读到的字符串里面存在'\0'字符就表示完整读取到了字符串(我们这里规定字符串只有最后有一个'\0'表示结束符)
                if (total>=sizeof(buffer))handle_error("message to long!\n");
            }
            int sent = 0;
            total = strlen(buffer) + 1;//老样子，将'\0'也一并发送过去
            while (sent < total){
                int ret = write(sock_client,buffer+sent,total-sent);
                if (ret == -1){
                    if (errno==EINTR)continue;
                    handle_error("write_server failed!\n");
                }
                sent += ret;
            }
            close(sock_client);
            // break;
            exit(0);//直接结束子进程，而不是break
        }
        close(sock_client);//关闭父进程里面的sock_client,这里比之前更底层！
        //以前以为close(sock_client)就会直接关闭掉sock_client,所以我最开始这里没写close(sock_client)，因为我知道这里的文件描述符(int类型)
        //| 层级   | 父进程               | 子进程               | 指向                    |
        // | ---- | ----------------- | ----------------- | --------------------- |
        // | 用户空间 | `sock_client = 4` | `sock_client = 4` | → 都指向同一个“socket 内核对象” |
        //都指向同一个内核对象，我怕直接在父进程里面关闭了会影响子进程的通信
        //但这里不会，因为内核对象有一个引用计数，创建这个对象引用计数+1，每次fork引用计数也急+1，每次close引用计数-1，所以我们在父进程里面close之后，引用计数=1
        //只有当引用计数=0时（等子进程里面的close），内核才会真正的关闭sock_client！
    }
    close(sock_server);
}
void test(int argv,char *args[]){
    pid_t pid = fork();
    if (pid > 0){//父进程创建服务器
        CreateServer(argv,args);
        int status = 0;
        wait(&status);
    }else if (pid == 0){//子进程创建客户端
        sleep(1);
        for (int i = 0;i < 5;i++){
            pid = fork();
            if (pid == 0){//对5个复制出来的子进程创建客户端
                CreateClient(argv,args);
                // break;
                exit(0);//直接结束子进程，而不是break
            }
        }
    }else handle_error("fork failed!\n");
}
int main(int argv,char *args[]){
    // signal(SIGCHLD,CloseZProcess);
    test(argv,args);
    return 0;
}

