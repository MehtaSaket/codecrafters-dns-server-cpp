#include <iostream>
#include <vector>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <cstring>

int main() {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;
    setbuf(stdout, NULL);

    int udpSocket;
    struct sockaddr_in clientAddress;

    // Create UDP socket
    udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
    if (udpSocket == -1) {
        std::cerr << "Socket creation failed: " << strerror(errno) << std::endl;
        return 1;
    }

    // Allow port reuse
    int reuse = 1;
    if (setsockopt(udpSocket, SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof(reuse)) < 0) {
        std::cerr << "SO_REUSEPORT failed: " << strerror(errno) << std::endl;
        return 1;
    }

    // Bind to port 2053
    sockaddr_in serv_addr = {.sin_family = AF_INET, .sin_port = htons(2053), .sin_addr = {htonl(INADDR_ANY)}};
    if (bind(udpSocket, reinterpret_cast<struct sockaddr*>(&serv_addr), sizeof(serv_addr)) != 0) {
        std::cerr << "Bind failed: " << strerror(errno) << std::endl;
        return 1;
    }

    char buffer[512];
    socklen_t clientAddrLen = sizeof(clientAddress);

    while (true) {
        int bytesRead = recvfrom(udpSocket, buffer, sizeof(buffer), 0,
                                 reinterpret_cast<struct sockaddr*>(&clientAddress), &clientAddrLen);
        if (bytesRead == -1) {
            perror("Error receiving data");
            break;
        }

        buffer[bytesRead] = '\0';

        unsigned char response[512];
        int offset = 0;

        // ------------------------
        // Parse DNS header
        // ------------------------
        unsigned short queryID = (buffer[0] << 8) | buffer[1];
        unsigned char opcode = (buffer[2] & 0x78) >> 3;
        unsigned char rd = buffer[2] & 0x01;
        unsigned short qdcount = (buffer[4] << 8) | buffer[5];

        // ------------------------
        // Construct DNS response header
        // ------------------------
        response[offset++] = buffer[0]; // ID high
        response[offset++] = buffer[1]; // ID low
        response[offset++] = 0x80 | (opcode << 3); // QR=1, copy OPCODE
        if (rd) response[offset-1] |= 0x01;        // RD flag
        response[offset++] = (opcode != 0) ? 0x04 : 0x00; // RCODE
        response[offset++] = buffer[4]; response[offset++] = buffer[5]; // QDCOUNT
        response[offset++] = 0x00; response[offset++] = 0x00;           // ANCOUNT placeholder
        response[offset++] = 0x00; response[offset++] = 0x00;           // NSCOUNT
        response[offset++] = 0x00; response[offset++] = 0x00;           // ARCOUNT

        int ancountOffset = 6; // will update after parsing questions

        // ------------------------
        // Parse questions
        // ------------------------
        std::vector<std::pair<int,int>> questionRanges;
        int qoffset = 12;

        for (int q = 0; q < qdcount; q++) {
            int start = qoffset;
            while (true) {
                if (buffer[qoffset] == 0x00) {
                    qoffset++; // null terminator
                    break;
                }
                if ((buffer[qoffset] & 0xC0) == 0xC0) {
                    qoffset += 2; // pointer
                    break;
                }
                qoffset++;
            }
            qoffset += 4; // TYPE + CLASS
            questionRanges.push_back({start, qoffset});
        }

        // ------------------------
        // Copy questions to response (uncompressed)
        // ------------------------
        for (auto& qrange : questionRanges) {
            int start = qrange.first;
            int end = qrange.second;
            int nameEnd = start;
            while (buffer[nameEnd] != 0x00) nameEnd++;

            // Copy domain name
            for (int i = start; i <= nameEnd; i++) response[offset++] = buffer[i];

            // Copy TYPE + CLASS
            for (int i = nameEnd+1; i < end; i++) response[offset++] = buffer[i];
        }

        // ------------------------
        // Add answer section (A record for each question)
        // ------------------------
        unsigned short ancount = questionRanges.size();
        response[ancountOffset] = (ancount >> 8) & 0xFF;
        response[ancountOffset + 1] = ancount & 0xFF;

        for (auto& qrange : questionRanges) {
            int start = qrange.first;
            int nameEnd = start;
            while(buffer[nameEnd] != 0x00) nameEnd++;

            // Copy domain name
            for (int i = start; i <= nameEnd; i++) response[offset++] = buffer[i];

            // TYPE A
            response[offset++] = 0x00; response[offset++] = 0x01;

            // CLASS IN
            response[offset++] = 0x00; response[offset++] = 0x01;

            // TTL 60 seconds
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
