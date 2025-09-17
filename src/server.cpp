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

        // ------------------------
        // Header section (12 bytes)
        // ------------------------
        response[offset++] = buffer[0]; // ID high byte
        response[offset++] = buffer[1]; // ID low byte
        response[offset++] = 0x80 | (opcode << 3); // QR=1, copy OPCODE
        if (rd) response[offset-1] |= 0x01;        // RD flag
        response[offset++] = 0x00; // RA=0, Z=0, RCODE=0
        if (opcode != 0) response[offset-1] |= 0x04; // RCODE=4 if not standard query

        response[offset++] = 0x00; response[offset++] = 0x01; // QDCOUNT = 1
        response[offset++] = 0x00; response[offset++] = 0x01; // ANCOUNT = 1
        response[offset++] = 0x00; response[offset++] = 0x00; // NSCOUNT = 0
        response[offset++] = 0x00; response[offset++] = 0x00; // ARCOUNT = 0

        // ------------------------
        // Question section
        // ------------------------
        int start = 12;
        int end =12;
        while(buffer[end]!=0x00){
            end++;
        }
        end++; //for Null terminator for domain name
        int len = end-start;
        for(int i=0;i<len;i++){
            response[offset++]=buffer[start+i];
        }
        response[offset++] = buffer[end++]; response[offset++] = buffer[end++]; // Type A
        response[offset++] = buffer[end++]; response[offset++] = buffer[end++]; // Class IN

        // ------------------------
        // Answer section
        // ------------------------
        response[offset++] = label1.size();
        for (char c : label1) response[offset++] = c;

        response[offset++] = label2.size();
        for (char c : label2) response[offset++] = c;

        response[offset++] = 0x00;        // Null terminator
        response[offset++] = 0x00; response[offset++] = 0x01; // Type A
        response[offset++] = 0x00; response[offset++] = 0x01; // Class IN

        response[offset++] = 0x00; response[offset++] = 0x00;
        response[offset++] = 0x00; response[offset++] = 0x04; // TTL = 4

        response[offset++] = 0x00; response[offset++] = 0x04; // RDLENGTH = 4
        response[offset++] = 0x08; response[offset++] = 0x08;
        response[offset++] = 0x08; response[offset++] = 0x08; // RDATA = 8.8.8.8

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
