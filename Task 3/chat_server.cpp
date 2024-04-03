#include <map>
// IOT socket api
#include <iot/socket.hpp>

#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sstream>
#include <algorithm>

#include "chat_ex1.hpp"

#define USER_ALL "__ALL"
#define USER_END "END"

/**
 * @brief map of current online clients
*/
typedef std::map<std::string, sockaddr_in *> online_users;

std::vector<std::string> usernames;

void handle_list(
    online_users& online_users, std::string username, std::string,
    struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop);

/**
 * @brief Send a given message to all clients
 *
 * @param msg to send
 * @param username used if  not to send to that particular user
 * @param online_users current online users
 * @param sock socket for communicting with client 
 * @param send_to_username determines also to send to username
*/
void send_all(
    chat::chat_message& msg, std::string username, online_users& online_users, 
    uwe::socket& sock, bool send_to_username = true) {
    for (const auto user: online_users) {    
        if ((send_to_username && user.first.compare(username) == 0) || user.first.compare(username) != 0) { 
            int len = sock.sendto(
                reinterpret_cast<const char*>(&msg), sizeof(chat::chat_message), 0,
                (sockaddr*)user.second, sizeof(struct sockaddr_in));
        }
    }   
}

/**
 * @brief handle sending an error and incoming error messages
 * 
 * Note: there should not be any incoming errors messages!
 * 
 * @param err code for error
 * @param client_address address of client to send message to
 * @param sock socket for communicting with client
 * @parm exit_loop set to true if event loop is to terminate
*/
void handle_error(uint16_t err, struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop) {
    auto msg = chat::error_msg(err);
    int len = sock.sendto(
        reinterpret_cast<const char*>(&msg), sizeof(chat::chat_message), 0,
        (sockaddr*)&client_address, sizeof(struct sockaddr_in));
}

/**
 * @brief handle broadcast message
 * 
 * @param online_users map of usernames to their corresponding IP:PORT address
 * @param username part of chat protocol packet
 * @param msg part of chat protocol packet
 * @param client_address address of client to send message to
 * @param sock socket for communicting with client
 * @parm exit_loop set to true if event loop is to terminate
*/
void handle_broadcast(
    online_users& online_users, std::string username, std::string msg,
    struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop) {
     DEBUG("Received broadcast\n");

    // send message to all users, except the one we received it from
    for (const auto user: online_users) {
        DEBUG("username %s\n", user.first.c_str());
        if (strcmp(inet_ntoa(client_address.sin_addr), inet_ntoa(user.second->sin_addr)) == 0 &&
            client_address.sin_port != user.second->sin_port) {
            // send BC
            auto m = chat::broadcast_msg(username, msg);
            int len = sock.sendto(
                reinterpret_cast<const char*>(&m), sizeof(chat::chat_message), 0,
                (sockaddr*)user.second, sizeof(struct sockaddr_in));
        }
        else {
            DEBUG("Not sending message to self: %s\n", msg.c_str());
        }
    }
}

/**
 * @brief handle join messageß
 * 
 * @param online_users map of usernames to their corresponding IP:PORT address
 * @param username part of chat protocol packet
 * @param msg part of chat protocol packet
 * @param client_address address of client to send message to
 * @param sock socket for communicting with client
 * @parm exit_loop set to true if event loop is to terminate
*/
void handle_join(
    online_users& online_users, std::string username, std::string, 
    struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop) {
    DEBUG("Received join\n");
    // first check user not already online
    if (auto search = online_users.find(username); search != online_users.end()) {
        handle_error(ERR_USER_ALREADY_ONLINE, client_address, sock, exit_loop);
    }
    else {
        // Allocate memory for the new user's address and copy the address
        sockaddr_in *newUserAddress = new sockaddr_in;
        *newUserAddress = client_address;
        // Add the new user to the online users map
        online_users[username] = newUserAddress;
        // Send back JACK message to the client that has joined
        auto jack_msg = chat::jack_msg();
        int value = sock.sendto(reinterpret_cast<const char*>(&jack_msg), sizeof(jack_msg), 0,
                    (sockaddr*)&client_address, sizeof(struct sockaddr_in));
        // Send broadcast to all other clients that a new user has joined
        std::string broadcast_message =" has joined the chat.";
        handle_broadcast(online_users, username, broadcast_message, client_address, sock, exit_loop);
        // Send list of all online users to the newly joined user
        handle_list(online_users, username, "", client_address, sock, exit_loop);
        std::string updatedUserList = ""; // Collect all usernames
        for (const auto& user : online_users) {
            updatedUserList += user.first + ":";
        }
        // Now send this list to all clients
        for (const auto& user : online_users) {
            auto list_msg = chat::list_msg(updatedUserList);
            sock.sendto(
                reinterpret_cast<const char*>(&list_msg), sizeof(chat::chat_message), 0,
                (sockaddr*)user.second, sizeof(struct sockaddr_in));
        }
    }
}

/**
 * @brief handle jack message
 * 
 * @param online_users map of usernames to their corresponding IP:PORT address
 * @param username part of chat protocol packet
 * @param msg part of chat protocol packet
 * @param client_address address of client to send message to
 * @param sock socket for communicting with client
 * @parm exit_loop set to true if event loop is to terminate
*/
void handle_jack(
    online_users& online_users, std::string username, std::string, 
    struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop) {
    DEBUG("Received jack\n");
    handle_error(ERR_UNEXPECTED_MSG, client_address, sock, exit_loop);
}

/**
 * @brief handle direct message
 * 
 * @param online_users map of usernames to their corresponding IP:PORT address
 * @param username part of chat protocol packet
 * @param msg part of chat protocol packet
 * @param client_address address of client to send message to
 * @param sock socket for communicting with client
 * @parm exit_loop set to true if event loop is to terminate
*/
void handle_directmessage(
    online_users& online_users, std::string username, std::string message,
    struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop) {
    

    std::string sender_user;
    bool sender_found = false;
    for (const auto& user : online_users) {
        if (user.second->sin_port == client_address.sin_port && user.second->sin_addr.s_addr == client_address.sin_addr.s_addr) {
            sender_user = user.first;
            sender_found = true;
            break;
        }
    }

    if (!sender_found) {
        DEBUG("Sender not found based on client address\n");
    }

    DEBUG("Received directmessage to %s\n", sender_user.c_str());

    // handle sending direct message
    auto search = online_users.find(username);
    if (search != online_users.end()) {
    
        DEBUG("found user dm\n");

        auto dm_msg = chat::dm_msg(sender_user, message);

        int send_result = sock.sendto(
            reinterpret_cast<const char*>(&dm_msg), sizeof(chat::chat_message), 0,
            (sockaddr*)search->second, sizeof(struct sockaddr_in));

        if (send_result < 0) {
            DEBUG("Error sending direct message from %s to %s\n", sender_user.c_str(), username.c_str());
        }
    } else {
        DEBUG("User %s not found for direct message\n", username.c_str());
        // TODO: error message
        auto msg = chat::error_msg(ERR_UNKNOWN_USERNAME);
        int len = sock.sendto(
            reinterpret_cast<const char*>(&msg), sizeof(chat::chat_message), 0,
            (sockaddr*)&client_address, sizeof(struct sockaddr_in));
        handle_error(ERR_UNKNOWN_USERNAME, client_address, sock, exit_loop); 
    }
}

/**
 * @brief handle list message
 * 
 * @param online_users map of usernames to their corresponding IP:PORT address
 * @param username part of chat protocol packet
 * @param msg part of chat protocol packet
 * @param client_address address of client to send message to
 * @param sock socket for communicting with client
 * @parm exit_loop set to true if event loop is to terminate
*/
void handle_list(
    online_users& online_users, std::string username, std::string,
    struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop) {
    DEBUG("Received list\n");

    int username_size = MAX_USERNAME_LENGTH;
    int message_size  = MAX_MESSAGE_LENGTH;

    char username_data[MAX_USERNAME_LENGTH] = { '\0' };
    char * username_ptr = &username_data[0];
    char message_data[MAX_MESSAGE_LENGTH] = { '\0' };
    char * message_ptr = &message_data[0];

    bool using_username = true;
    bool full = false;

    for (const auto user: online_users) {
        if (using_username) {
            if (username_size - (user.first.length()+1) >= 0) {
                memcpy(username_ptr, user.first.c_str(), user.first.length());
                *(username_ptr+user.first.length()) = ':';
                username_ptr = username_ptr+user.first.length()+1;
                username_size = username_size - (user.first.length()+1);
                username_data[MAX_USERNAME_LENGTH - username_size] = '\0';
            }
            else {
                using_username = false;
            }
        }

        // otherwise we fill the message field
        if(!using_username) {
            if (message_size - (user.first.length()+1) >= 0) {
                memcpy(message_ptr, user.first.c_str(), user.first.length());
                *(message_ptr+user.first.length()) = ':';
                message_ptr = message_ptr+user.first.length()+1;
                message_size = message_size - (user.first.length()+1);
            }
            else {
                // we are full and we need to send packet and start again
                chat::chat_message msg{chat::LIST, '\0', '\0'};
                username_data[MAX_USERNAME_LENGTH - username_size] = '\0';
                memcpy(msg.username_, &username_data[0], MAX_USERNAME_LENGTH - username_size );
                message_data[MAX_MESSAGE_LENGTH - message_size] = '\0';
                memcpy(msg.message_, &message_data[0], MAX_MESSAGE_LENGTH - message_size );

                // 
                if (username.compare("__ALL") == 0) {
                    send_all(msg, "__ALL", online_users, sock);
                }
                else {
                    int len = sock.sendto(
                        reinterpret_cast<const char*>(&msg), sizeof(chat::chat_message), 0,
                        (sockaddr*)&client_address, sizeof(struct sockaddr_in));
                }

                username_size = MAX_USERNAME_LENGTH;
                message_size  = MAX_MESSAGE_LENGTH;

                username_ptr = &username_data[0];
                message_ptr = &message_data[0];

                using_username = false;
            }
        }
    }

    if (using_username) {
        if (username_size >= 4) { 
            // enough space to store end in username
            memcpy(&username_data[MAX_USERNAME_LENGTH - username_size], USER_END, strlen(USER_END) );
            username_size = username_size - (strlen(USER_END)+1);
        }
        else {
            username_size = username_size + 1; // this enables overwriting the last ':'
            using_username = false;
        }
    }
    
    if (!using_username) {

    }

    chat::chat_message msg{chat::LIST, '\0', '\0'};
    username_data[MAX_USERNAME_LENGTH - username_size] = '\0';
    DEBUG("username_data = %s\n", username_data);
    memcpy(msg.username_, &username_data[0], MAX_USERNAME_LENGTH - username_size );
    message_data[MAX_MESSAGE_LENGTH - message_size] = '\0';
    memcpy(msg.message_, &message_data[0], MAX_MESSAGE_LENGTH - message_size );

    if (username.compare("__ALL") == 0) {
        send_all(msg, "__ALL", online_users, sock);
    }
    else {
        int len = sock.sendto(
            reinterpret_cast<const char*>(&msg), sizeof(chat::chat_message), 0,
            (sockaddr*)&client_address, sizeof(struct sockaddr_in));
    }
}

/**
 * @brief handle leave message
 * 
 * @param online_users map of usernames to their corresponding IP:PORT address
 * @param username part of chat protocol packet
 * @param msg part of chat protocol packet
 * @param client_address address of client to send message to
 * @param sock socket for communicting with client
 * @parm exit_loop set to true if event loop is to terminate
*/
void handle_leave(
    online_users& online_users, std::string username, std::string,
    struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop) {
    DEBUG("Received leave\n");

    username = "";
    // find username
    for (const auto user: online_users) {
        if (strcmp(inet_ntoa(client_address.sin_addr), inet_ntoa(user.second->sin_addr)) == 0 &&
            client_address.sin_port == user.second->sin_port) {
                username = user.first;
        }
    }
    DEBUG("%s is leaving the sever\n", username.c_str());

    if (username.length() == 0) {
        // this should never happen
        handle_error(ERR_UNKNOWN_USERNAME, client_address, sock, exit_loop); 
    }
    else if (auto search = online_users.find(username); search != online_users.end()) {
        // first free memory for sockaddr
        struct sockaddr_in * addr = search->second;
        delete addr;

        // now delete from username map
        online_users.erase(search);

        // finally send back LACK
        auto msg = chat::lack_msg();
        int len = sock.sendto(
            reinterpret_cast<const char*>(&msg), sizeof(chat::chat_message), 0,
            (sockaddr*)&client_address, sizeof(struct sockaddr_in));

        handle_broadcast(online_users, username, "has left the server", client_address, sock, exit_loop);
        msg = chat::chat_message{chat::LEAVE, '\0', '\0'};
        memcpy(msg.username_, username.c_str(), username.length()+1);
        send_all(msg, username, online_users, sock, false);
    }
    else {
        handle_error(ERR_UNKNOWN_USERNAME, client_address, sock, exit_loop); 
    }
}

/**
 * @brief handle lack message
 * 
 * @param online_users map of usernames to their corresponding IP:PORT address
 * @param username part of chat protocol packet
 * @param msg part of chat protocol packet
 * @param client_address address of client to send message to
 * @param sock socket for communicting with client
 * @parm exit_loop set to true if event loop is to terminate
*/
void handle_lack(
    online_users& online_users, std::string username, std::string,
    struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop) {
    DEBUG("Received lack\n");
    handle_error(ERR_UNEXPECTED_MSG, client_address, sock, exit_loop);
}

/**
 * @brief handle exit message
 * 
 * @param online_users map of usernames to their corresponding IP:PORT address
 * @param username part of chat protocol packet
 * @param msg part of chat protocol packet
 * @param client_address address of client to send message to
 * @param sock socket for communicting with client
 * @parm exit_loop set to true if event loop is to terminate
*/
void handle_exit(
    online_users& online_users, std::string username, std::string, 
    struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop) {
    
    DEBUG("Received exit\n");

    // Prepare the exit message to send to each user
    auto exit_msg = chat::exit_msg(); // Assuming exit_msg() creates an appropriate message object

    for (auto& user : online_users) {
        // Send the exit message to each user
        int len = sock.sendto(
            reinterpret_cast<const char*>(&exit_msg), sizeof(exit_msg), 0,
            (sockaddr*)user.second, sizeof(struct sockaddr_in));

        if (len < 0) {
            DEBUG("Error sending exit message to %s\n", user.first.c_str());
        }

        // Free the memory allocated for the user's sockaddr_in structure
        delete user.second;
    }

    // Clear the online_users map after freeing the allocated memory
    online_users.clear();

    // leave this code as it is required for exiting
    exit_loop = true;
}

/**
 * @brief
 * 
 * @param online_users map of usernames to their corresponding IP:PORT address
 * @param username part of chat protocol packet
 * @param msg part of chat protocol packet
 * @param client_address address of client to send message to
 * @param sock socket for communicting with client
 * @parm exit_loop set to true if event loop is to terminate
*/
void handle_error(
    online_users& online_users, std::string username, std::string, 
    struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop) {
     DEBUG("Received error\n");
}

/**

 * @brief Map of current online clients

*/

std::map<std::string, std::vector<std::string>> groups;

std::vector<std::string> member_usernames;

void handle_creategroup(
    online_users& online_users, std::string groupname, std::string username, 
    struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop) {
    username = "";
    // find username
    for (const auto user: online_users) {
        if (strcmp(inet_ntoa(client_address.sin_addr), inet_ntoa(user.second->sin_addr)) == 0 &&
            client_address.sin_port == user.second->sin_port) {
                username = user.first;
        }
    }

    std::string members;
    // The group does not exist, so create it
    
    // Use a stringstream to split the members string by commas
    std::stringstream ss(groupname);
    std::string member;
    bool firststring = true;
    while (getline(ss, member, ',')) {
        if (firststring) {
            groupname = member; // Save the first member as groupname
            firststring = false; // Reset the flag so this block doesn't run again
            continue; // Skip the rest of the loop for the first member
        }
        // check if the member exists in `online_users` before adding
        if (online_users.find(member) != online_users.end()) {
            member_usernames.push_back(member);
            DEBUG ("member added to group: %s\n", member.c_str());
        }
    }

    if (groups.find(groupname) == groups.end()) {

        // Now `member_usernames` contains all valid, online members to be added to the group
        groups[groupname] = member_usernames;
        DEBUG("Group %s created with %lu members\n", groupname.c_str(), member_usernames.size());
        std::string groupmessage = "has created group: " + groupname;

        handle_broadcast(online_users, username, groupmessage, client_address, sock, exit_loop);

        DEBUG ("group created %s\n", groupname.c_str());
        auto group_msg = chat::create_group(groupname, member);
        sock.sendto(reinterpret_cast<const char*>(&group_msg), sizeof(chat::chat_message), 0,
                    (sockaddr*)&client_address, sizeof(struct sockaddr_in));
    } else {
        // Group already exists, send an error message
        handle_error(ERR_UNKNOWN_USERNAME, client_address, sock, exit_loop);
        DEBUG ("Error group already exists\n");
    }
};

void handle_messagegroup(
    online_users& online_users, std::string groupname, std::string username, 
    struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop) {
    username = "";
    // find username
    for (const auto user: online_users) {
        if (strcmp(inet_ntoa(client_address.sin_addr), inet_ntoa(user.second->sin_addr)) == 0 &&
            client_address.sin_port == user.second->sin_port) {
                username = user.first;
        }
    }

    std::stringstream ss(groupname);
    std::string message;
    bool firststring = true;
    while (getline(ss, message, ',')) {
        if (firststring) {
            groupname = message; // Save the first message as groupname
            firststring = false; // Reset the flag so this block doesn't run again
            continue; // Skip the rest of the loop for the first message
        }
    }

    if (groups.find(groupname) != groups.end()) {
        DEBUG ("group found\n");
        if (std::find(member_usernames.begin(), member_usernames.end(), username) != member_usernames.end()) { // Sender is a group member
        for (const auto& member : member_usernames) {
            if (member != username) {
                auto it = online_users.find(member);
                if (it != online_users.end()) {
                    // Now, 'it->second' should point to the actual sockaddr_in structure or a pointer to it
                    auto& member_address = *(it->second); // Dereference if it's a pointer

                    DEBUG ("message sent to %s\n", member.c_str());

                    auto group_message = chat::group_message(groupname, message);

                    int send_message = sock.sendto(
                        reinterpret_cast<const char*>(&group_message), sizeof(chat::chat_message), 0,
                        (sockaddr*)&member_address, sizeof(struct sockaddr_in));
                }
            }
        }
        }
    } else {
        DEBUG("Group %s not found for group message\n", groupname.c_str());
    }
};


/**
 * @brief function table, mapping command type to handler.
*/
void (*handle_messages[12])(online_users&, std::string, std::string, struct sockaddr_in&, uwe::socket&, bool& exit_loop) = {
    handle_join, handle_jack, handle_broadcast, handle_directmessage,
    handle_list, handle_leave, handle_lack, handle_exit, handle_creategroup,handle_messagegroup, handle_error,
};

/**
 * @brief server for chat protocol
*/
void server() {
    // keep track of online users
    online_users online_users;

    // port to start the server on

	// socket address used for the server
	struct sockaddr_in server_address;
	memset(&server_address, 0, sizeof(server_address));
	server_address.sin_family = AF_INET;

	// htons: host to network short: transforms a value in host byte
	// ordering format to a short value in network byte ordering format
	server_address.sin_port = htons(SERVER_PORT);

	// htons: host to network long: same as htons but to long
	// server_address.sin_addr.s_addr = htonl(INADDR_ANY);
	// creates binary representation of server name and stores it as sin_addr
	inet_pton(AF_INET, uwe::get_ipaddr().c_str(), &server_address.sin_addr);

    // create a UDP socket
	uwe::socket sock{AF_INET, SOCK_DGRAM, 0};

	sock.bind((struct sockaddr *)&server_address, sizeof(server_address));

	// socket address used to store client address
	struct sockaddr_in client_address;
	size_t client_address_len = 0;

	char buffer[sizeof(chat::chat_message)];
    DEBUG("Entering server loop\n");
    bool exit_loop = false;
	for (;!exit_loop;) {
        int len = sock.recvfrom(
			buffer, sizeof(buffer), 0, (struct sockaddr *)&client_address, &client_address_len);

      
        // DEBUG("Received message:\n");
        if (len == sizeof(chat::chat_message)) {
            // handle incoming packet
            chat::chat_message * message = reinterpret_cast<chat::chat_message*>(buffer);
            auto type = static_cast<chat::chat_type>(message->type_);
            std::string username{(const char*)&message->username_[0]};
            std::string msg{(const char*)&message->message_[0]};
            // std::string groupname{(const char*)&message->groupname_[0]};
            // std::vector <std::string> groupusers;
            
            if (is_valid_type(type)) {
                DEBUG("handling msg type %d\n", type);
                // valid type, so dispatch message handler
                handle_messages[type](online_users, username, msg, client_address, sock, exit_loop);
            }
        }
        else {
            DEBUG("Unexpected packet length\n");
        }
    }
}

/**
 * @brief entry point for chat server application
*/
int main(void) { 
    // Set server IP address
    uwe::set_ipaddr("192.168.1.100");
    server();

    return 0;
}