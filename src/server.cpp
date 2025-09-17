#include <iostream>
#include <vector>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>

int main() {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;
    setbuf(stdout, NULL);

    int udpSocket;
    struct sockaddr_in clientAddress;

    udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
    if (udpSocket == -1) { perror("Socket creation failed"); return 1; }

    int reuse = 1;
    if (setsockopt(udpSocket, SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof(reuse)) < 0) {
        perror("SO_REUSEPORT failed"); return 1;
    }

    sockaddr_in serv_addr = { .sin_family = AF_INET, .sin_port = htons(2053),
                              .sin_addr = { htonl(INADDR_ANY) } };
    if (bind(udpSocket, reinterpret_cast<struct sockaddr*>(&serv_addr), sizeof(serv_addr)) != 0) {
        perror("Bind failed"); return 1;
    }

    char buffer[512];
    socklen_t clientAddrLen = sizeof(clientAddress);

    while (true) {
        int bytesRead = recvfrom(udpSocket, buffer, sizeof(buffer), 0,
                                 reinterpret_cast<struct sockaddr*>(&clientAddress), &clientAddrLen);
        if (bytesRead == -1) { perror("recvfrom failed"); break; }

        unsigned char response[512];
        int offset = 0;

        // ------------------------
        // Parse DNS header
        // ------------------------
        unsigned short qdcount = (buffer[4] << 8) | buffer[5];

        // Copy ID and set flags: QR=1, copy OPCODE, copy RD
        response[offset++] = buffer[0];
        response[offset++] = buffer[1];
        response[offset++] = 0x80 | (buffer[2] & 0x78); // QR=1 + OPCODE
        if (buffer[2] & 0x01) response[offset-1] |= 0x01; // RD
        response[offset++] = 0x00; // RA=0, Z=0, RCODE=0

        // Copy QDCOUNT, ANCOUNT (set to number of questions), NSCOUNT, ARCOUNT
        response[offset++] = buffer[4];
        response[offset++] = buffer[5]; // QDCOUNT
        response[offset++] = 0x00;
        response[offset++] = qdcount;   // ANCOUNT = number of questions
        response[offset++] = 0x00; response[offset++] = 0x00; // NSCOUNT
        response[offset++] = 0x00; response[offset++] = 0x00; // ARCOUNT

        // ------------------------
        // Parse all questions
        // ------------------------
        std::vector<std::pair<int,int>> questionRanges;
        int qoffset = 12;
        for (int i = 0; i < qdcount; i++) {
            int start = qoffset;
            while (buffer[qoffset] != 0x00) {
                if ((buffer[qoffset] & 0xC0) == 0xC0) { qoffset += 2; break; }
                qoffset++;
            }
            if (buffer[qoffset] == 0x00) qoffset++; // null terminator
            qoffset += 4; // TYPE + CLASS
            questionRanges.push_back({start, qoffset});
        }

        // ------------------------
        // Copy all questions first
        // ------------------------
        for (auto &qrange : questionRanges) {
            for (int i = qrange.first; i < qrange.second; i++) {
                response[offset++] = buffer[i];
            }
        }

        // ------------------------
        // Then add all answers
        // ------------------------
        for (auto &qrange : questionRanges) {
            int start = qrange.first;
            int nameEnd = start;
            while (buffer[nameEnd] != 0x00) nameEnd++;

            // Copy domain name
            for (int i = start; i <= nameEnd; i++) response[offset++] = buffer[i];

            // TYPE A
            response[offset++] = 0x00; response[offset++] = 0x01;

            // CLASS IN
            response[offset++] = 0x00; response[offset++] = 0x01;

            // TTL = 60 seconds
            response[offset++] = 0x00; response[offset++] = 0x00;
            response[offset++] = 0x00; response[offset++] = 0x3C;

            // RDLENGTH = 4
            response[offset++] = 0x00; response[offset++] = 0x04;

            // RDATA = 8.8.8.8
            response[offset++] = 0x08; response[offset++] = 0x08;
            response[offset++] = 0x08; response[offset++] = 0x08;
        }

        // ------------------------
        // Send response
        // ------------------------
        sendto(udpSocket, response, offset, 0,
               reinterpret_cast<struct sockaddr*>(&clientAddress), sizeof(clientAddress));
    }

    close(udpSocket);
    return 0;
}
