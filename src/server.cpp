#include <iostream>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>

int main() {
    // Flush after every std::cout / std::cerr
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

    // Disable output buffering for stdout
    setbuf(stdout, NULL);

    int udpSocket;
    struct sockaddr_in clientAddress;

    // Create UDP socket
    udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
    if (udpSocket == -1) {
        std::cerr << "Socket creation failed: " << strerror(errno) << std::endl;
        return 1;
    }

    // Bind to port 2053
    sockaddr_in serv_addr = { .sin_family = AF_INET,
                              .sin_port = htons(2053),
                              .sin_addr = { htonl(INADDR_ANY) } };

    if (bind(udpSocket, reinterpret_cast<struct sockaddr*>(&serv_addr), sizeof(serv_addr)) != 0) {
        std::cerr << "Bind failed: " << strerror(errno) << std::endl;
        return 1;
    }

    char buffer[512];
    socklen_t clientAddrLen = sizeof(clientAddress);

    while (true) {
        // Receive DNS query
        int bytesRead = recvfrom(udpSocket, buffer, sizeof(buffer), 0,
                                 reinterpret_cast<struct sockaddr*>(&clientAddress),
                                 &clientAddrLen);
        if (bytesRead == -1) {
            perror("Error receiving data");
            break;
        }

        // Extract transaction ID from query
        unsigned char queryIDHigh = buffer[0];
        unsigned char queryIDLow  = buffer[1];

        unsigned char response[512];
        int offset = 0;

        // ===== HEADER SECTION =====
        response[offset++] = queryIDHigh; // Transaction ID high
        response[offset++] = queryIDLow;  // Transaction ID low
        response[offset++] = 0x80;        // Flags high (QR=1 for response)
        response[offset++] = 0x00;        // Flags low
        response[offset++] = 0x00;        
        response[offset++] = 0x01;        // QDCOUNT = 1 (one question)
        response[offset++] = 0x00;
        response[offset++] = 0x01;        // ANCOUNT = 1 (one answer)
        response[offset++] = 0x00;
        response[offset++] = 0x00;        // NSCOUNT = 0
        response[offset++] = 0x00;
        response[offset++] = 0x00;        // ARCOUNT = 0

        // ===== QUESTION SECTION =====
        std::string label1 = "codecrafters";
        response[offset++] = label1.size();
        for (char c : label1) response[offset++] = c;

        std::string label2 = "io";
        response[offset++] = label2.size();
        for (char c : label2) response[offset++] = c;

        response[offset++] = 0x00;        // End of labels
        response[offset++] = 0x00;
        response[offset++] = 0x01;        // Type A
        response[offset++] = 0x00;
        response[offset++] = 0x01;        // Class IN

        // ===== ANSWER SECTION =====
        // Use the same labels as question (no compression for now)
        response[offset++] = label1.size();
        for (char c : label1) response[offset++] = c;

        response[offset++] = label2.size();
        for (char c : label2) response[offset++] = c;

        response[offset++] = 0x00;        // End of labels

        response[offset++] = 0x00;
        response[offset++] = 0x01;        // Type A
        response[offset++] = 0x00;
        response[offset++] = 0x01;        // Class IN

        response[offset++] = 0x00;
        response[offset++] = 0x00;
        response[offset++] = 0x00;
        response[offset++] = 0x04;        // TTL = 4 seconds

        response[offset++] = 0x00;
        response[offset++] = 0x04;        // RDLENGTH = 4 bytes

        // RDATA: IPv4 address 8.8.8.8
        response[offset++] = 0x08;
        response[offset++] = 0x08;
        response[offset++] = 0x08;
        response[offset++] = 0x08;

        // Send DNS response
        if (sendto(udpSocket, response, offset, 0,
                   reinterpret_cast<struct sockaddr*>(&clientAddress),
                   sizeof(clientAddress)) == -1) {
            perror("Failed to send response");
        }
    }

    close(udpSocket);
    return 0;
}
