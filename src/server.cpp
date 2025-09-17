#include <iostream>
#include <vector>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <arpa/inet.h>

// Parse a QNAME (handles label compression)
std::vector<unsigned char> parse_qname(const unsigned char *buffer, int &offset) {
    std::vector<unsigned char> qname;
    int pos = offset;
    int jumped = -1;

    while (true) {
        unsigned char len = buffer[pos];

        if ((len & 0xC0) == 0xC0) {
            // Compression pointer
            uint16_t pointer;
            std::memcpy(&pointer, buffer + pos, 2);
            pointer = ntohs(pointer) & 0x3FFF;
            if (jumped == -1) offset = pos + 2;
            pos = pointer;
        } else if (len == 0) {
            qname.push_back(0);
            if (jumped == -1) offset = pos + 1;
            break;
        } else {
            qname.push_back(len);
            pos++;
            for (int i = 0; i < len; i++) {
                qname.push_back(buffer[pos]);
                pos++;
            }
        }
    }

    return qname;
}

// Build DNS header
int build_dns_header(unsigned char *response, uint16_t id, uint16_t flags, uint16_t qdcount, uint16_t ancount) {
    int offset = 0;
    uint16_t net_id = htons(id);
    std::memcpy(response + offset, &net_id, 2); offset += 2;
    std::memcpy(response + offset, &flags, 2); offset += 2;

    uint16_t net_qd = htons(qdcount);
    std::memcpy(response + offset, &net_qd, 2); offset += 2;

    uint16_t net_an = htons(ancount);
    std::memcpy(response + offset, &net_an, 2); offset += 2;

    uint16_t net_ns = htons(0);
    std::memcpy(response + offset, &net_ns, 2); offset += 2;

    uint16_t net_ar = htons(0);
    std::memcpy(response + offset, &net_ar, 2); offset += 2;

    return offset;
}

// Append question or answer to response
int append_question_or_answer(unsigned char *response, int offset, const std::vector<unsigned char> &qname, uint16_t type, uint16_t qclass, uint32_t ttl = 0, const unsigned char *rdata = nullptr, uint16_t rdlength = 0) {
    std::memcpy(response + offset, qname.data(), qname.size());
    offset += qname.size();

    uint16_t net_type = htons(type);
    std::memcpy(response + offset, &net_type, 2); offset += 2;

    uint16_t net_class = htons(qclass);
    std::memcpy(response + offset, &net_class, 2); offset += 2;

    if (ttl > 0 && rdata != nullptr) {
        uint32_t net_ttl = htonl(ttl);
        std::memcpy(response + offset, &net_ttl, 4); offset += 4;

        uint16_t net_rdlength = htons(rdlength);
        std::memcpy(response + offset, &net_rdlength, 2); offset += 2;

        std::memcpy(response + offset, rdata, rdlength); offset += rdlength;
    }

    return offset;
}

int main() {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;
    setbuf(stdout, NULL);

    int udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
    if (udpSocket < 0) { perror("Socket creation failed"); return 1; }

    int reuse = 1;
    setsockopt(udpSocket, SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof(reuse));

    sockaddr_in serv_addr = { .sin_family = AF_INET, .sin_port = htons(2053), .sin_addr = { htonl(INADDR_ANY) } };
    if (bind(udpSocket, (struct sockaddr*)&serv_addr, sizeof(serv_addr)) != 0) { perror("Bind failed"); return 1; }

    char buffer[512];
    socklen_t clientAddrLen = sizeof(serv_addr);
    struct sockaddr_in clientAddress;

    while (true) {
        int bytesRead = recvfrom(udpSocket, buffer, sizeof(buffer), 0, (struct sockaddr*)&clientAddress, &clientAddrLen);
        if (bytesRead < 0) { perror("recvfrom failed"); break; }

        uint16_t req_id = ntohs(*(uint16_t*)buffer);
        uint16_t req_flags = ntohs(*(uint16_t*)(buffer + 2));
        uint16_t qdcount = ntohs(*(uint16_t*)(buffer + 4));
        uint16_t opcode = (req_flags >> 11) & 0xF;
        uint16_t rd = (req_flags >> 8) & 0x1;

        uint16_t rcode = (opcode == 0) ? 0 : 4;
        uint16_t resp_flags = htons((1 << 15) | (opcode << 11) | (rd << 8) | rcode);

        // Parse all questions
        int q_offset = 12;
        std::vector<std::vector<unsigned char>> questions;
        std::vector<uint16_t> qtypes, qclasses;

        for (int i = 0; i < qdcount; i++) {
            std::vector<unsigned char> qname = parse_qname((unsigned char*)buffer, q_offset);
            questions.push_back(qname);

            uint16_t qtype = ntohs(*(uint16_t*)(buffer + q_offset)); q_offset += 2;
            uint16_t qclass = ntohs(*(uint16_t*)(buffer + q_offset)); q_offset += 2;
            qtypes.push_back(qtype); qclasses.push_back(qclass);
        }

        unsigned char response[512];
        int offset = build_dns_header(response, req_id, resp_flags, qdcount, qdcount); // ANCOUNT = QDCOUNT

        // Append questions
        for (int i = 0; i < qdcount; i++)
            offset = append_question_or_answer(response, offset, questions[i], qtypes[i], qclasses[i]);

        // Append answers
        unsigned char rdata[4] = {8,8,8,8};
        for (int i = 0; i < qdcount; i++)
            offset = append_question_or_answer(response, offset, questions[i], 1, 1, 60, rdata, 4);

        sendto(udpSocket, response, offset, 0, (struct sockaddr*)&clientAddress, clientAddrLen);
    }

    close(udpSocket);
    return 0;
}
