#include <iostream>
#include <vector>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

std::vector<unsigned char> parse_qname(const unsigned char *buffer, int &offset) {
    std::vector<unsigned char> qname;
    int pos = offset, jumped = -1;

    while (true) {
        unsigned char len = buffer[pos];
        if ((len & 0xC0) == 0xC0) {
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

// Append question or answer
int append_question_or_answer(unsigned char *response, int offset,
                              const std::vector<unsigned char> &qname,
                              uint16_t type, uint16_t qclass,
                              uint32_t ttl=0, const unsigned char *rdata=nullptr, uint16_t rdlength=0) {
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

// Send single question to resolver and get answer
std::vector<unsigned char> forward_query(const std::vector<unsigned char> &question,
                                         uint16_t qtype, uint16_t qclass,
                                         const std::string &resolver_ip, uint16_t resolver_port,
                                         uint16_t client_id) {
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in resolver_addr{};
    resolver_addr.sin_family = AF_INET;
    resolver_addr.sin_port = htons(resolver_port);
    inet_pton(AF_INET, resolver_ip.c_str(), &resolver_addr.sin_addr);

    unsigned char packet[512];
    int offset = 0;

    // Header
    uint16_t net_id = htons(client_id);
    std::memcpy(packet + offset, &net_id, 2); offset += 2;
    uint16_t flags = htons(0x0100); // standard query
    std::memcpy(packet + offset, &flags, 2); offset += 2;

    uint16_t qdcount = htons(1), ancount = 0, nscount = 0, arcount = 0;
    std::memcpy(packet + offset, &qdcount, 2); offset += 2;
    std::memcpy(packet + offset, &ancount, 2); offset += 2;
    std::memcpy(packet + offset, &nscount, 2); offset += 2;
    std::memcpy(packet + offset, &arcount, 2); offset += 2;

    // Question
    std::memcpy(packet + offset, question.data(), question.size());
    offset += question.size();
    uint16_t net_type = htons(qtype);
    uint16_t net_class = htons(qclass);
    std::memcpy(packet + offset, &net_type, 2); offset += 2;
    std::memcpy(packet + offset, &net_class, 2); offset += 2;

    sendto(sock, packet, offset, 0, (sockaddr*)&resolver_addr, sizeof(resolver_addr));

    unsigned char response[512];
    socklen_t addrlen = sizeof(resolver_addr);
    int resp_len = recvfrom(sock, response, sizeof(response), 0, (sockaddr*)&resolver_addr, &addrlen);

    close(sock);
    return std::vector<unsigned char>(response, response + resp_len);
}

int main(int argc, char **argv) {
    if (argc < 3 || std::string(argv[1]) != "--resolver") {
        std::cerr << "Usage: ./server --resolver <ip>:<port>\n";
        return 1;
    }

    std::string resolver = argv[2];
    auto pos = resolver.find(':');
    std::string resolver_ip = resolver.substr(0, pos);
    uint16_t resolver_port = std::stoi(resolver.substr(pos + 1));

    int udpSocket = socket(AF_INET, SOCK_DGRAM, 0);
    sockaddr_in serv_addr{};
    serv_addr.sin_family = AF_INET;
    serv_addr.sin_port = htons(2053);
    serv_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    bind(udpSocket, (sockaddr*)&serv_addr, sizeof(serv_addr));

    char buffer[512];
    socklen_t clientAddrLen = sizeof(serv_addr);
    sockaddr_in clientAddress{};

    while (true) {
        int bytesRead = recvfrom(udpSocket, buffer, sizeof(buffer), 0, (sockaddr*)&clientAddress, &clientAddrLen);

        uint16_t client_id = ntohs(*(uint16_t*)buffer);
        uint16_t qdcount = ntohs(*(uint16_t*)(buffer + 4));
        int q_offset = 12;

        std::vector<std::vector<unsigned char>> questions;
        std::vector<uint16_t> qtypes, qclasses;
        for (int i = 0; i < qdcount; i++) {
            auto qname = parse_qname((unsigned char*)buffer, q_offset);
            questions.push_back(qname);

            uint16_t qtype = ntohs(*(uint16_t*)(buffer + q_offset)); q_offset += 2;
            uint16_t qclass = ntohs(*(uint16_t*)(buffer + q_offset)); q_offset += 2;
            qtypes.push_back(qtype); qclasses.push_back(qclass);
        }

        // Forward each question individually and collect answers
        std::vector<std::vector<unsigned char>> answers;
        for (int i = 0; i < qdcount; i++) {
            auto resp = forward_query(questions[i], qtypes[i], qclasses[i],
                                      resolver_ip, resolver_port, client_id);

            // Skip header (12 bytes) + question section to extract answer
            int resp_offset = 12;
            while (resp_offset < resp.size() && resp[resp_offset] != 0) resp_offset++;
            resp_offset += 5; // null + type + class
            // Copy answer section
            answers.push_back(std::vector<unsigned char>(resp.begin() + resp_offset, resp.end()));
        }

        // Build final response
        unsigned char response[512];
        int offset = 0;
        uint16_t flags = htons(0x8180); // standard response
        uint16_t ancount = htons(answers.size());

        // Header
        uint16_t net_id = htons(client_id);
        std::memcpy(response + offset, &net_id, 2); offset += 2;
        std::memcpy(response + offset, &flags, 2); offset += 2;
        uint16_t net_qdcount = htons(qdcount);
        std::memcpy(response + offset, &net_qdcount, 2); offset += 2;
        std::memcpy(response + offset, &ancount, 2); offset += 2;
        uint16_t net_ns = htons(0), net_ar = htons(0);
        std::memcpy(response + offset, &net_ns, 2); offset += 2;
        std::memcpy(response + offset, &net_ar, 2); offset += 2;

        // Copy all questions
        for (int i = 0; i < qdcount; i++) {
            std::memcpy(response + offset, questions[i].data(), questions[i].size());
            offset += questions[i].size();
            uint16_t net_type = htons(qtypes[i]);
            uint16_t net_class = htons(qclasses[i]);
            std::memcpy(response + offset, &net_type, 2); offset += 2;
            std::memcpy(response + offset, &net_class, 2); offset += 2;
        }

        // Copy all answers
        for (auto &ans : answers) {
            std::memcpy(response + offset, ans.data(), ans.size());
            offset += ans.size();
        }

        sendto(udpSocket, response, offset, 0, (sockaddr*)&clientAddress, clientAddrLen);
    }

    close(udpSocket);
    return 0;
}
