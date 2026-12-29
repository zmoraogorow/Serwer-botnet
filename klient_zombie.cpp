#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <iostream>
#include <string>

//narazie serwer tylko wypisuje wiadomosc ktora dostal od serwera, nic po za tym nie robi jest tylko po to zeby przetestowac dzialanie serwera

int main(int argc, char* argv[]) {
    const std::string serverIp = (argc >= 2) ? argv[1] : "127.0.0.1";
    const uint16_t serverPort = (argc >= 3) ? static_cast<uint16_t>(std::stoi(argv[2])) : 1100;

    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        std::cerr << "Nie udalo sie utworzyc gniazda\n";
        return 1;
    }

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(serverPort);
    if (inet_pton(AF_INET, serverIp.c_str(), &serverAddr.sin_addr) <= 0) {
        std::cerr << "Niepoprawny adres IP: " << serverIp << "\n";
        close(sock);
        return 1;
    }

    if (connect(sock, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) < 0) {
        std::cerr << "Nie udalo sie polaczyc z serwerem " << serverIp << ":" << serverPort << "\n";
        close(sock);
        return 1;
    }

    std::cout << "Polaczono z serwerem " << serverIp << ":" << serverPort << std::endl;

    std::array<char, 2000> buffer{};
    std::string pending;

    while (true) {
        ssize_t n = recv(sock, buffer.data(), buffer.size(), 0);
        if (n < 0) {
            if (errno == EINTR) continue;
            std::cerr << "Blad odbioru danych\n";
            break;
        }
        if (n == 0) {
            std::cout << "Serwer zakonczyl polaczenie\n";
            break;
        }

        pending.append(buffer.data(), static_cast<size_t>(n));

        size_t pos = 0;
        while ((pos = pending.find('\n')) != std::string::npos) {
            std::string message = pending.substr(0, pos);
            pending.erase(0, pos + 1);
            std::cout << "Odebrano: " << message << std::endl;
        }
    }

    if (!pending.empty()) {
        std::cout << "Odebrano: " << pending << std::endl;
    }

    close(sock);
    return 0;
}
