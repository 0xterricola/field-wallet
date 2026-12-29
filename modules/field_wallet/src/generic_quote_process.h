// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
// Launch only package-controlled executable paths with public bounded JSON,
// never shell, environment-supplied paths, wallet configuration or secrets.
// This process wrapper is available solely in the isolated adapter build.
#include <nlohmann/json.hpp>
#include <cerrno>
#include <dlfcn.h>
#include <filesystem>
#include <sys/stat.h>
#include <chrono>
#include <fcntl.h>
#include <optional>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include <string>
#include <string_view>

namespace field::generic_approval {
// Locate the verified helper adjacent to this loaded Field Core plugin. The
// LGX manifest covers the executable and its packaged dependencies. A normal
// app can never supply this path; there is no PATH search or runtime override.
inline std::optional<std::string> packagedFieldHelper(const char* name)
{
    if(std::string_view(name)!="field-unsigned-quote" && std::string_view(name)!="field-read-receipt")return std::nullopt;
    Dl_info info{};
    if(!dladdr(reinterpret_cast<void*>(&packagedFieldHelper),&info)||!info.dli_fname)return std::nullopt;
    std::error_code ec;
    auto module=std::filesystem::canonical(info.dli_fname,ec);
    if(ec||!module.is_absolute())return std::nullopt;
    auto helper=module.parent_path()/name;
    struct stat st{};
    if(::lstat(helper.c_str(),&st)||!S_ISREG(st.st_mode)||!(st.st_mode&0111)||
       (st.st_mode&0022)||::access(helper.c_str(),X_OK))return std::nullopt;
    return helper.string();
}
inline std::optional<std::string> packagedQuoteHelper(){return packagedFieldHelper("field-unsigned-quote");}
inline std::optional<nlohmann::json> runTrustedQuoteHelper(
    const std::string& helper,const std::string& r0vm,const nlohmann::json& input,
    const std::string& expected_format="field-official-root-quote/1")
{
    // The caller supplies compile-time package paths, not provider data.
    if(helper.empty()||helper[0]!='/'||(!r0vm.empty()&&r0vm[0]!='/'))return std::nullopt;
    const auto json=input.dump();
    if(json.empty()||json.size()>8*1024*1024)return std::nullopt;
    int fd[2];if(socketpair(AF_UNIX,SOCK_STREAM,0,fd))return std::nullopt;
    struct Pair{int* p;~Pair(){for(int i=0;i<2;++i)if(p[i]>=0)close(p[i]);}} pair{fd};
    // Avoid accidentally using a standard descriptor if the host closed it.
    if(fd[0]<3||fd[1]<3)return std::nullopt;
    for(int d:fd)if(fcntl(d,F_SETFD,FD_CLOEXEC)<0)return std::nullopt;
#if defined(__APPLE__)
    int nosig=1;if(setsockopt(fd[0],SOL_SOCKET,SO_NOSIGPIPE,&nosig,sizeof(nosig)))return std::nullopt;
#endif
    posix_spawn_file_actions_t actions;
    if(posix_spawn_file_actions_init(&actions))return std::nullopt;
    struct Actions{posix_spawn_file_actions_t* p;~Actions(){posix_spawn_file_actions_destroy(p);}} a{&actions};
    if(posix_spawn_file_actions_adddup2(&actions,fd[1],STDIN_FILENO)||
       posix_spawn_file_actions_adddup2(&actions,fd[1],STDOUT_FILENO)||
       posix_spawn_file_actions_addopen(&actions,STDERR_FILENO,"/dev/null",O_WRONLY,0)||
       posix_spawn_file_actions_addclose(&actions,fd[0])||
       posix_spawn_file_actions_addclose(&actions,fd[1]))return std::nullopt;
    posix_spawnattr_t attrs;if(posix_spawnattr_init(&attrs))return std::nullopt;
    struct Attrs{posix_spawnattr_t* p;~Attrs(){posix_spawnattr_destroy(p);}} at{&attrs};
    short flags=POSIX_SPAWN_SETPGROUP;
#if defined(__APPLE__)
    flags|=POSIX_SPAWN_CLOEXEC_DEFAULT;
#elif defined(__GLIBC__) && __GLIBC_PREREQ(2,34)
    if(posix_spawn_file_actions_addclosefrom_np(&actions,3))return std::nullopt;
#else
    // Do not launch on platforms without a verified descriptor-close API.
    return std::nullopt;
#endif
    if(posix_spawnattr_setflags(&attrs,flags)||posix_spawnattr_setpgroup(&attrs,0))return std::nullopt;
    std::string server="RISC0_SERVER_PATH="+r0vm,home="HOME=/var/empty",log="RUST_LOG=off";
    char* argv[]={const_cast<char*>(helper.c_str()),nullptr};
    char* env[]={home.data(),log.data(),r0vm.empty()?nullptr:server.data(),nullptr};
    pid_t pid=-1;
    if(posix_spawn(&pid,helper.c_str(),&actions,&attrs,argv,env))return std::nullopt;
    close(fd[1]);fd[1]=-1;
    auto killChild=[&](){kill(-pid,SIGKILL);int status;while(waitpid(pid,&status,0)<0&&errno==EINTR){};};
    auto f=fcntl(fd[0],F_GETFL);if(f<0||fcntl(fd[0],F_SETFL,f|O_NONBLOCK)){killChild();return std::nullopt;}
    // Receipt lookups are status reads; a slow remote sequencer must not
    // run out the module host's 20s RPC deadline. The wallet may reconcile
    // later. Computational quote/catalog helpers retain their prior budget.
    const auto deadline=std::chrono::steady_clock::now()+
        std::chrono::seconds(expected_format=="field-sequencer-receipt/1"?10:30);
    std::size_t offset=0;bool closed=false,eof=false;
    // Only the two fixed, pinned catalog results may exceed the original
    // quote response bound. Other public quote/receipt formats remain 8 KiB.
    const std::size_t output_limit=(expected_format=="field-token-private-catalog/1" ||
                                    expected_format=="field-ata-catalog/1")
        ? 1024*1024+4096 : 8192;
    std::string output;output.reserve(1024);
    while(!eof&&std::chrono::steady_clock::now()<deadline){
        struct pollfd p{fd[0],static_cast<short>(POLLIN|(!closed?POLLOUT:0)),0};
        int ready=poll(&p,1,100);if(ready<0){if(errno==EINTR)continue;break;}if(!ready)continue;
        if(!closed&&(p.revents&POLLOUT)){
#if defined(__APPLE__)
            auto n=send(fd[0],json.data()+offset,json.size()-offset,0);
#else
            auto n=send(fd[0],json.data()+offset,json.size()-offset,MSG_NOSIGNAL);
#endif
            if(n>0)offset+=static_cast<std::size_t>(n);
            else if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)break;
            if(offset==json.size()){shutdown(fd[0],SHUT_WR);closed=true;}
        }
        if(p.revents&(POLLIN|POLLHUP)){
            char buffer[1024];auto n=recv(fd[0],buffer,sizeof(buffer),0);
            if(n>0){if(output.size()+static_cast<std::size_t>(n)>output_limit)break;output.append(buffer,n);}
            else if(n==0)eof=true;
            else if(errno!=EAGAIN&&errno!=EWOULDBLOCK&&errno!=EINTR)break;
        }
        if(p.revents&(POLLERR|POLLNVAL))break;
    }
    if(!closed||!eof){killChild();return std::nullopt;}
    int status=0;bool exited=false;
    while(std::chrono::steady_clock::now()<deadline){
        auto r=waitpid(pid,&status,WNOHANG);if(r==pid){exited=true;break;}
        if(r<0&&errno!=EINTR)break;
        poll(nullptr,0,20);
    }
    if(!exited){killChild();return std::nullopt;}
    if(!WIFEXITED(status)||WEXITSTATUS(status)!=0)return std::nullopt;
    auto result=nlohmann::json::parse(output,nullptr,false);
    if(!result.is_object()||!result.contains("ok")||result["ok"]!=true||
       (!result.contains("format")||!result["format"].is_string()||
        result["format"]!=expected_format))return std::nullopt;
    return result;
}
} // namespace field::generic_approval
