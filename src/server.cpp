#include <iostream>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>

int main() {
    // Flush after every std::cout / std::cerr
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    // Disable output buffering
    setbuf(stdout, NULL);

    int udpSocket;
    struct sockaddr_in clientAddress;

    udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
    if (udpSocket == -1) {
        std::cerr << "Socket creation failed: " << strerror(errno) << std::endl;
        return 1;
    }

    int reuse = 1;
    if (setsockopt(udpSocket, SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof(reuse)) < 0) {
        std::cerr << "SO_REUSEPORT failed: " << strerror(errno) << std::endl;
        return 1;
    }

    sockaddr_in serv_addr = {
        .sin_family = AF_INET,
        .sin_port = htons(2053),
        .sin_addr = { htonl(INADDR_ANY) },
    };

    if (bind(udpSocket, reinterpret_cast<struct sockaddr*>(&serv_addr), sizeof(serv_addr)) != 0) {
        std::cerr << "Bind failed: " << strerror(errno) << std::endl;
        return 1;
    }

    int bytesRead;
    char buffer[512];
    socklen_t clientAddrLen = sizeof(clientAddress);

    while (true) {
        bytesRead = recvfrom(udpSocket, buffer, sizeof(buffer), 0,
                             reinterpret_cast<struct sockaddr*>(&clientAddress), &clientAddrLen);
        if (bytesRead == -1) {
            perror("Error receiving data");
            break;
        }

        buffer[bytesRead] = '\0';
        std::cout << "Received " << bytesRead << " bytes: " << buffer << std::endl;

        // Build response
        unsigned char response[512];
        int offset = 0;

        // Header (12 bytes)
        response[offset++] = 0x04;  // ID high byte
        response[offset++] = 0xD2;  // ID low byte
        response[offset++] = 0x80;  // Flags high byte (QR=1)
        response[offset++] = 0x00;  // Flags low byte
        response[offset++] = 0x00;  
        response[offset++] = 0x01;  // QDCOUNT = 1
        response[offset++] = 0x00;
        response[offset++] = 0x00;  // ANCOUNT = 0
        response[offset++] = 0x00;
        response[offset++] = 0x00;  // NSCOUNT = 0
        response[offset++] = 0x00;
        response[offset++] = 0x00;  // ARCOUNT = 0

        // Question section: codecrafters.io
        std::string label1 = "codecrafters";
        response[offset++] = label1.size();
        for (char c : label1) response[offset++] = c;

        std::string label2 = "io";
        response[offset++] = label2.size();
        for (char c : label2) response[offset++] = c;

        response[offset++] = 0x00;        // End of domain
        response[offset++] = 0x00;        // Type A = 1
        response[offset++] = 0x01;
        response[offset++] = 0x00;        // Class IN = 1
        response[offset++] = 0x01;

        // Send response with correct length
        if (sendto(udpSocket, response, offset, 0,
                   reinterpret_cast<struct sockaddr*>(&clientAddress), sizeof(clientAddress)) == -1) {
            perror("Failed to send response");
        }
    }

    close(udpSocket);
    return 0;
}
