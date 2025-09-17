#include <iostream>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>

int main() {
    // Flush after every std::cout / std::cerr
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;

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

    // Set SO_REUSEPORT
    int reuse = 1;
    if (setsockopt(udpSocket, SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof(reuse)) < 0) {
        std::cerr << "SO_REUSEPORT failed: " << strerror(errno) << std::endl;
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

    int bytesRead;
    char buffer[512];
    socklen_t clientAddrLen = sizeof(clientAddress);

    while (true) {
        // Receive data
        bytesRead = recvfrom(udpSocket, buffer, sizeof(buffer), 0,
                             reinterpret_cast<struct sockaddr*>(&clientAddress), &clientAddrLen);
        if (bytesRead == -1) {
            perror("Error receiving data");
            break;
        }

        buffer[bytesRead] = '\0';
        std::cout << "Received " << bytesRead << " bytes." << std::endl;

        unsigned char response[512];
        int offset = 0;

        // ------------------------
        // Parse DNS query header
        // ------------------------
        unsigned short queryId = (buffer[0] << 8) | buffer[1];       // ID
        unsigned char qr     = (buffer[2] & 0x80) >> 7;              // QR bit
        unsigned char opcode = (buffer[2] & 0x78) >> 3;              // OPCODE (4 bits)
        unsigned char rd     = buffer[2] & 0x01;                     // Recursion Desired
        unsigned short qdcount = (buffer[4]<<8)|buffer[5];
        // ------------------------
        // Header section (12 bytes)
        // ------------------------
        response[offset++] = buffer[0]; // ID high byte
        response[offset++] = buffer[1]; // ID low byte
        response[offset++] = 0x80 | (opcode << 3); // QR=1, copy OPCODE
        if (rd) response[offset-1] |= 0x01;        // RD flag
        response[offset++] = 0x00; // RA=0, Z=0, RCODE=0
        if (opcode != 0) response[offset-1] |= 0x04; // RCODE=4 if not standard query

        response[offset++] = buffer[4]; response[offset++] = buffer[5]; // QDCOUNT = 1
        response[offset++] = 0x00; response[offset++] = 0x01; // ANCOUNT = 1
        response[offset++] = 0x00; response[offset++] = 0x00; // NSCOUNT = 0
        response[offset++] = 0x00; response[offset++] = 0x00; // ARCOUNT = 0

        // ------------------------
        // Parse questions
        // ------------------------
        std::vector<std::pair<int,int>> questionRanges;
        int qoffset = 12;
        for (int q=0; q<qdcount; q++) {
            int start = qoffset;
            while (buffer[qoffset] != 0x00) {
                // handle compression pointer
                if ((buffer[qoffset] & 0xC0) == 0xC0) {
                    qoffset += 2;
                    break;
                }
                qoffset++;
            }
            if (buffer[qoffset] == 0x00) qoffset++; // null terminator
            qoffset += 4; // TYPE + CLASS
            questionRanges.push_back({start, qoffset});
        }

        // ------------------------
        // Copy question section (uncompressed)
        // ------------------------
        for (auto& qrange : questionRanges) {
            int start = qrange.first;
            int end = qrange.second;

            int nameEnd = start;
            while (buffer[nameEnd] != 0x00) nameEnd++;
            for (int i=start; i<=nameEnd; i++) response[offset++] = buffer[i];

            // TYPE + CLASS
            response[offset++] = buffer[nameEnd+1];
            response[offset++] = buffer[nameEnd+2];
            response[offset++] = buffer[nameEnd+3];
            response[offset++] = buffer[nameEnd+4];
        }

        // ------------------------
        // Add answer section (A record for each question)
        // ------------------------
        int ancountOffset = 6; // ANCOUNT is at bytes 6-7
        unsigned short ancount = questionRanges.size();
        response[ancountOffset] = (ancount >> 8) & 0xFF;
        response[ancountOffset+1] = ancount & 0xFF;

        for (auto& qrange : questionRanges) {
            int start = qrange.first;

            int nameEnd = start;
            while(buffer[nameEnd] != 0x00) nameEnd++;
            for(int i=start; i<=nameEnd; i++) response[offset++] = buffer[i];

            // TYPE A
            response[offset++] = 0x00;
            response[offset++] = 0x01;

            // CLASS IN
            response[offset++] = 0x00;
            response[offset++] = 0x01;

            // TTL (example: 60 seconds)
            response[offset++] = 0x00;
            response[offset++] = 0x00;
            response[offset++] = 0x00;
            response[offset++] = 0x3C;

            // RDLENGTH = 4
            response[offset++] = 0x00;
            response[offset++] = 0x04;

            // RDATA (IP = 8.8.8.8)
            response[offset++] = 0x08;
            response[offset++] = 0x08;
            response[offset++] = 0x08;
            response[offset++] = 0x08;
        }

        // ------------------------
        // Send response
        // ------------------------
        if (sendto(udpSocket, response, offset, 0,
                   reinterpret_cast<struct sockaddr*>(&clientAddress), sizeof(clientAddress)) == -1) {
            perror("Failed to send response");
        }
    }

    close(udpSocket);
    return 0;
}
