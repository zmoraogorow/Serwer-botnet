#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>

std::mutex coutMutex;

// Rejestr polaczonych klientow. Kazdy watek ma wlasne lacze (pipe):
// watek glowny pisze do lacza, watek klienta czyta i przesyla dane do gniazda.
std::mutex clientsMutex;
std::map<int, int> clients;  // gniazdo klienta -> koniec lacza do zapisu

void log(const std::string& text) {
    std::lock_guard<std::mutex> lock(coutMutex);
    std::cout << text << std::endl;
}

// write() moze zapisac tylko czesc danych, dlatego w petli
bool writeAll(int fd, const char* data, size_t size) {
    while (size > 0) {
        ssize_t n = write(fd, data, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        data += n;
        size -= static_cast<size_t>(n);
    }
    return true;
}

void socketThread(int clientSocket, int pipeRead) {
    log("New thread started");

    std::array<char, 2000> buffer{};

    // Czekamy jednoczesnie na dane od klienta i na polecenie od watku glownego
    pollfd fds[2] = {{clientSocket, POLLIN, 0}, {pipeRead, POLLIN, 0}};

    while (true) {
        if (poll(fds, 2, -1) < 0) {
            if (errno == EINTR) continue;
            break;
        }

        // Polecenie od watku glownego (przydzielona podsiec)
        if (fds[1].revents & POLLIN) {
            ssize_t n = read(pipeRead, buffer.data(), buffer.size());
            if (n <= 0 || !writeAll(clientSocket, buffer.data(), static_cast<size_t>(n))) {
                break;
            }
        }

        // Wiadomosc od klienta (odsylana z powrotem, jak dotychczas)
        if (fds[0].revents & (POLLIN | POLLHUP | POLLERR)) {
            ssize_t n = recv(clientSocket, buffer.data(), buffer.size(), 0);
            if (n <= 0) break;

            std::string message(buffer.data(), static_cast<size_t>(n));
            log(message);

            std::this_thread::sleep_for(std::chrono::seconds(1));
            if (!writeAll(clientSocket, message.data(), message.size())) break;
        }
    }

    // Najpierw wyrejestrowanie, dopiero potem zamkniecie deskryptorow
    {
        std::lock_guard<std::mutex> lock(clientsMutex);
        close(clients[clientSocket]);
        clients.erase(clientSocket);
    }
    close(pipeRead);
    close(clientSocket);
    log("Exit socketThread");
}

void acceptThread(int serverSocket) {
    while (true) {
        int newSocket = accept(serverSocket, nullptr, nullptr);
        if (newSocket < 0) {
            log("Accept failed");
            std::this_thread::sleep_for(std::chrono::seconds(1));
            continue;
        }

        int pipeFd[2];
        if (pipe(pipeFd) < 0) {
            log("Failed to create pipe");
            close(newSocket);
            continue;
        }

        std::lock_guard<std::mutex> lock(clientsMutex);
        try {
            std::thread(socketThread, newSocket, pipeFd[0]).detach();
            clients[newSocket] = pipeFd[1];
        } catch (const std::system_error& e) {
            log(std::string("Failed to create thread: ") + e.what());
            close(pipeFd[0]);
            close(pipeFd[1]);
            close(newSocket);
        }
    }
}

std::string toString(uint32_t address) {
    in_addr in{};
    in.s_addr = htonl(address);
    char text[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &in, text, sizeof(text));
    return text;
}

// przyjmuje x.x.x.x/maska i przypisuje wartosci string do sieci i maski
bool parseNetwork(const std::string& line, std::string& ip, int& prefix) {
    size_t slash = line.find('/');
    if (slash == std::string::npos) return false;
 
    ip = line.substr(0, slash);                 
    std::string mask = line.substr(slash + 1);  
 
    // maska: 1 lub 2 cyfry, inaczej stoi moglby rzucic wyjatek
    if (mask.empty() || mask.size() > 2 || mask.find_first_not_of("0123456789") != std::string::npos) {
        return false;
    }
    prefix = std::stoi(mask);
 
    // inet_addr zwraca INADDR_NONE, gdy adres jest niepoprawny
    if (inet_addr(ip.c_str()) == INADDR_NONE && ip != "255.255.255.255") return false;
 
    return prefix <= 32;
}

// pyta uzytkownika a siec, rozdziela siec miedzy wszystkich polaczonych klientow i wysyla im pierwszy i ostatni adres do przeszukania
void distributeSubnets() {
    std::cout << "Podaj siec (x.x.x.x/maska): " << std::flush;
    std::string line;
    if (!std::getline(std::cin, line)) return;
 
    std::string ip;
    int prefix = 0;
    if (!parseNetwork(line, ip, prefix)) {
        log("Niepoprawny format sieci");
        return;
    }
 
    uint32_t address = ntohl(inet_addr(ip.c_str()));
 
    // Wyzerowanie bitow hosta (np. 192.168.1.77/24 -> 192.168.1.0/24)
    uint32_t mask = prefix == 0 ? 0 : 0xFFFFFFFFu << (32 - prefix);
    uint32_t network = address & mask;
 
    std::lock_guard<std::mutex> lock(clientsMutex);
    if (clients.empty()) {
        log("Brak polaczonych klientow");
        return;
    }
 
    // Dla /31 i /32 nie ma adresow hostow w tym rozumieniu
    if (prefix > 30) {
        log("Siec jest za mala (maksymalnie /30)");
        return;
    }
 
    // Bez adresu sieci i adresu rozgloszeniowego
    uint64_t hosts = (uint64_t{1} << (32 - prefix)) - 2;
    uint64_t perClient = hosts / clients.size();
    uint64_t rest = hosts % clients.size();  // tylu klientow dostanie o 1 adres wiecej
 
    uint32_t first = network + 1;
    for (const auto& [clientSocket, pipeWrite] : clients) {
        uint64_t count = perClient;
        if (rest > 0) {
            ++count;
            --rest;
        }
        if (count == 0) {
            log("Dla czesci klientow zabraklo adresow");
            break;
        }
 
        uint32_t last = static_cast<uint32_t>(first + count - 1);
 
        // Klient dostaje: "S<pierwszy_adres>-<ostatni_adres>\n"
        // klient bedzie musial rozpoznawac co ma robic po tym co jest w pierwszej literze wiadomosci 
        std::string range = toString(first) + "-" + toString(last);
        std::string message = "S" + range + "\n";
        if (writeAll(pipeWrite, message.data(), message.size())) {
            log("Klient (gniazdo " + std::to_string(clientSocket) + "): S" + range);
        }
        first = last + 1;
    }
}

void printMenu() {
    log("\n1. Skanuj siec\n2. Rozpocznij atak");
}

int main() {
    // Zapis do rozlaczonego klienta ma zwracac blad, a nie zabijac serwera
    std::signal(SIGPIPE, SIG_IGN);

    int serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket < 0) {
        std::cerr << "Failed to create socket\n";
        return 1;
    }

    int opt = 1;
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in serverAddr{};
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(1100);
    serverAddr.sin_addr.s_addr = htonl(INADDR_ANY);

    if (bind(serverSocket, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) < 0) {
        std::cerr << "Bind failed\n";
        close(serverSocket);
        return 1;
    }

    if (listen(serverSocket, 50) == 0) {
        std::cout << "Listening\n";
    } else {
        std::cerr << "Listen error\n";
        close(serverSocket);
        return 1;
    }

    // accept() blokuje, wiec przyjmowanie klientow dziala w osobnym watku
    std::thread(acceptThread, serverSocket).detach();

    std::string choice;
    while (true) {
        printMenu();
        if (!std::getline(std::cin, choice)) break; 

        if (choice == "1") {
            distributeSubnets();
        } else if (choice == "2") {
            // na razie nic
        } else {
            log("Nieznana opcja");
        }
    }

    // Watki nadal dzialaja, wiec konczymy bez niszczenia obiektow globalnych
    std::cout.flush();
    std::_Exit(0);
}