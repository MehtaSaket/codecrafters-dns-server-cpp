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

    std::cout << "Logs from your program will appear here!" << std::endl;

    int udpSocket;
    struct sockaddr_in clientAddress;

    // Create UDP socket
    udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
    if (udpSocket == -1) {
        std::cerr << "Socket creation failed: " << strerror(errno) << std::endl;
        return 1;
    }

    // Server address
    sockaddr_in serv_addr = {};
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(2053);         // Port 2053
    serv_addr.sin_addr.s_addr = htonl(INADDR_ANY);

    // Bind socket
    if (bind(udpSocket, reinterpret_cast<struct sockaddr*>(&serv_addr), sizeof(serv_addr)) != 0) {
        std::cerr << "Bind failed: " << strerror(errno) << std::endl;
        return 1;
    }

    int bytesRead;
    char buffer[512];
    socklen_t clientAddrLen = sizeof(clientAddress);

    while (true) {
        // Receive DNS query
        bytesRead = recvfrom(udpSocket, buffer, sizeof(buffer), 0,
                             reinterpret_cast<struct sockaddr*>(&clientAddress), &clientAddrLen);
        if (bytesRead == -1) {
            perror("Error receiving data");
            break;
        }

        buffer[bytesRead] = '\0';
        std::cout << "Received " << bytesRead << " bytes: " << buffer << std::endl;

        unsigned char response[512];
        int offset = 0;

        // -------------------
        // Header Section
        // -------------------
        response[offset++] = 0x04; // ID high byte
        response[offset++] = 0xD2; // ID low byte
        response[offset++] = 0x80; // Flags high (QR=1)
        response[offset++] = 0x00; // Flags low
        response[offset++] = 0x00;
        response[offset++] = 0x01; // QDCOUNT = 1 (1 question)
        response[offset++] = 0x00;
        response[offset++] = 0x01; // ANCOUNT = 1 (1 answer)
        response[offset++] = 0x00;
        response[offset++] = 0x00; // NSCOUNT = 0
        response[offset++] = 0x00;
        response[offset++] = 0x00; // ARCOUNT = 0

        // -------------------
        // Question Section
        // -------------------
        std::string label1 = "codecrafters";
        response[offset++] = label1.size(); // length of first label
        for (int i = 0; i < label1.size(); i++) {
            response[offset++] = label1[i];  // first label content
        }

        std::string label2 = "io";
        response[offset++] = label2.size(); // length of second label
        for (int i = 0; i < label2.size(); i++) {
            response[offset++] = label2[i];  // second label content
        }

        response[offset++] = 0x00; // null byte terminates domain name
        response[offset++] = 0x00; // QTYPE high
        response[offset++] = 0x01; // QTYPE = 1 (A record)
        response[offset++] = 0x00; // QCLASS high
        response[offset++] = 0x01; // QCLASS = 1 (IN)

        // -------------------
        // Answer Section
        // -------------------
        response[offset++] = label1.size(); // first label length
        for (int i = 0; i < label1.size(); i++) {
            response[offset++] = label1[i]; // first label
        }

        response[offset++] = label2.size(); // second label length
        for (int i = 0; i < label2.size(); i++) {
            response[offset++] = label2[i]; // second label
        }

        response[offset++] = 0x00; // null byte terminates domain name

        response[offset++] = 0x00; // TYPE high
        response[offset++] = 0x01; // TYPE = 1 (A record)
        response[offset++] = 0x00; // CLASS high
        response[offset++] = 0x01; // CLASS = 1 (IN)
        response[offset++] = 0x00;
        response[offset++] = 0x00;
        response[offset++] = 0x00;
        response[offset++] = 0x04; // TTL = 4 seconds
        response[offset++] = 0x00;
        response[offset++] = 0x04; // RDLENGTH = 4 bytes (IPv4)
        response[offset++] = 0x08;
        response[offset++] = 0x08;
        response[offset++] = 0x08;
        response[offset++] = 0x08; // RDATA = 8.8.8.8

        // Send DNS response
        if (sendto(udpSocket, response, offset, 0,
                   reinterpret_cast<struct sockaddr*>(&clientAddress), sizeof(clientAddress)) == -1) {
            perror("Failed to send response");
        }
    }

    close(udpSocket);
    return 0;
}
