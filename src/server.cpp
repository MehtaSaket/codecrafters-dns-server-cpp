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

    // You can use print statements as follows for debugging, they'll be visible when running tests.
    std::cout << "Logs from your program will appear here!" << std::endl;

      // Uncomment this block to pass the first stage
   int udpSocket;
   struct sockaddr_in clientAddress;
//  
   udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
   if (udpSocket == -1) {
       std::cerr << "Socket creation failed: " << strerror(errno) << "..." << std::endl;
       return 1;
   }

   // Since the tester restarts your program quite often, setting REUSE_PORT
   // ensures that we don't run into 'Address already in use' errors
   int reuse = 1;
   if (setsockopt(udpSocket, SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof(reuse)) < 0) {
       std::cerr << "SO_REUSEPORT failed: " << strerror(errno) << std::endl;
       return 1;
   }

   sockaddr_in serv_addr = { .sin_family = AF_INET,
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
       // Receive data
       bytesRead = recvfrom(udpSocket, buffer, sizeof(buffer), 0, reinterpret_cast<struct sockaddr*>(&clientAddress), &clientAddrLen);
       if (bytesRead == -1) {
           perror("Error receiving data");
           break;
       }

       buffer[bytesRead] = '\0';
       std::cout << "Received " << bytesRead << " bytes: " << buffer << std::endl;
 
       unsigned char response[512];
       int offset=0;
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
       // Create an empty response
      // char response[1] = { '\0' };

       // Send response
       if (sendto(udpSocket, response, offset, 0, reinterpret_cast<struct sockaddr*>(&clientAddress), sizeof(clientAddress)) == -1) {
           perror("Failed to send response");
       }
   }

   close(udpSocket);

    return 0;
}
