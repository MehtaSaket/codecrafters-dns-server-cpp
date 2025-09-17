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
       //Parse query Header
       unsigned short queryId =  (buffer[0]<<8)|buffer[1];
       unsigned char  qr = (buffer[2]&0x80)>>7; 
       unsigned char opcode = (buffer[2]&0x78)>>3; 
       unsigned char rd = (buffer[2]&0x01); 
       //Header Section
       response[offset++]=buffer[0]; //ID
       response[offset++]=buffer[1];
       response[offset++]=0x80|(opcode<<3);
       if(rd) response[offset-1] |=0x01; //FLAG
       response[offset++]=0x00;
       if(opcode!=0) response[offset-1]|=0x04;
       response[offset++]=0x00; //Question Count (QDCOUNT)
       response[offset++]=0x01;  
       response[offset++]=0x00; //Answer Record Count (ANCOUNT)
       response[offset++]=0x01;
       response[offset++]=0x00; //Authority Record Count (NSCOUNT)
       response[offset++]=0x00;
       response[offset++]=0x00; //Additional Record Count (ARCOUNT)
       response[offset++]=0x00;
         //Questtion section
       std::string label1 = "codecrafters";
       response[offset++]=label1.size(); //size1
       for(int i=0;i<label1.size();i++){
        response[offset++]= label1[i];  //name1
       }
       std::string label2 = "io"; //size2
       response[offset++]=label2.size();
       for(int i=0;i<label2.size();i++){
        response[offset++]=label2[i];  //name2
       }
       response[offset++]=0x00; //null byte
       response[offset++]=0x00; //type
       response[offset++]=0x01;
       response[offset++]=0x00; //class
       response[offset++]=0x01;
         //Answer section
       response[offset++]=label1.size();
       for(int i=0;i<label1.size();i++){
        response[offset++]= label1[i]; 
       }
       response[offset++]=label2.size();
       for(int i=0;i<label2.size();i++){
        response[offset++]=label2[i];
       }
       response[offset++]=0x00;

       response[offset++]=0x00; //type
       response[offset++]=0x01;
       response[offset++]=0x00; //class
       response[offset++]=0x01;

       response[offset++]=0x00; //TTL (Time-To-Live)
       response[offset++]=0x00;
       response[offset++]=0x00;
       response[offset++]=0x04;

       response[offset++]=0x00; //Length (RDLENGTH)
       response[offset++]=0x04;

       response[offset++]=0x08;  //Data (RDATA) ex: 8.8.8.8 = \x08\x08\x08\x08
       response[offset++]=0x08;
       response[offset++]=0x08;
       response[offset++]=0x08;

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