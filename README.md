# iot_ws2_part2

This project is a chat application that supports real-time communication between clients through a central server. Supporting both direct and broadcast messaging.

## Prerequisites
- C++17 compatible compiler (e.g., `g++` or `clang++`)
- Make (for building the application)

## Installation
1. Clone the repository to your local machine:

```bash
git clone https://gitlab.uwe.ac.uk/o2-halasa/iot_ws2_part2.git
```

## Building and Running

Packets must be clear at the start, to clear packets:

```bash
/opt/iot/bin/packets_clear
```

To compile the code:

```bash
make all
```

To run the server code:

```bash
./chat_server
```

Open new terminals to run the client code:

```bash
./chat_client <ip address> <port number> <username>
```

## Features

### 1. User Management

Supports dynamic user connection and disconnection.

As for the dynamic **connection** this code is in the client code where when the user joins it sends a join message to the server and wait for the server to sen back a jack message.

```c++
    chat::chat_message msg = chat::join_msg(username);

    // send data
	int len = sock.sendto(
        reinterpret_cast<const char*>(&msg), sizeof(chat::chat_message), 0,
	    (sockaddr*)&server_address, sizeof(server_address));
        
    DEBUG("Join message (%s) sent, waiting for JACK\n", username.c_str());
    // wait for JACK
    sock.recvfrom(reinterpret_cast<char*>(&msg), sizeof(chat::chat_message), 0, nullptr, nullptr);
```

Here in the server code it first checks if the user is already in the server and if not memory is allocated for the new address of the client that is about to join and the new user is added to the users map then a jack message is sent bak to the client, a broadcast is also sent to all users to notify them about the user that joined and the list will be updated for the user that joined and then the list for all other users will be updated by using a for loop.

```c++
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
```

As for the dynamic **disconnection** this code is in the client code where firstly it checks if if the jack message is received then a GUI (graphical user interface) and a comunication channel is created, a check is done to see if colons are found if so another check is done to see what is the word before the colon and this is the switch case statement, it has more case arguments but I am only showing the leave. So if the user wrote "leave:" the client would send a leave message to the server, the GUI would close from here and the rest of the things would be done from the server.

```c++
    if (msg.type_ == chat::JACK) {
        DEBUG("Received jack\n");

        // create GUI thread and communication channels
        auto [gui_thread, gui_tx, gui_rx] = chat::make_gui();
        auto [rec_thread, rec_rx] = make_receiver(&sock);

        // going to need recv thread for messages from server

        bool exit_loop = false;
        for(;!exit_loop;) {
            // check and see if any GUI messages to handle
            if (!gui_rx.empty() && !sent_leave) {
                auto result = gui_rx.recv();
                if (result) {
                    auto cmds = split(*result, ':');
                    if (cmds.size() > 1) {
                        chat::chat_type type = to_type(cmds[0]);
                        switch(type) {
                            case chat::LEAVE: {
                                DEBUG("Received LEAVE from GUI\n");

                                chat::chat_message leave_msg = chat::leave_msg();

                                sock.sendto(reinterpret_cast<const char*>(&leave_msg), sizeof(chat::chat_message), 0,
                                            (sockaddr*)&server_address, sizeof(server_address));

                                sent_leave = true;

                                exit_loop = true;
                                // you need to fill in
                                break;
                            }
```

Here in the server code it will find the address of the user leaving, then it would free up the memory for the socket adrees the user was using and delete the user from the user map and send a lack message, and broadcasts to all users who left the server.

```c++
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
```

There is an other way of disconnection which is exit, the difference between exit and leave is that it take one user to run the exit command and the whole server would shutdown.

here is the server code:

```c++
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
```

Here is the client code:

```c++
case chat::EXIT: {
    DEBUG("Received Exit from GUI\n");
        // Prepare EXIT message to notify server
        chat::chat_message exit_msg = chat::exit_msg();

        // Send the EXIT message to the server
        sock.sendto(reinterpret_cast<const char*>(&exit_msg), sizeof(chat::chat_message), 0,
                    (sockaddr*)&server_address, sizeof(server_address));

        // Set the sent_leave flag to ensure the receiver thread exits if waiting for LACK after LEAVE
        sent_leave = true;

        // Set flag to exit the main loop
        exit_loop = true;
    break;
}
```

### 2. Broadcasting

The server can broadcast messages to all connected clients.

Here in the server code broadcast is used to send everyone a message a user has sent, and if the loop found the user that sent the message it would skip them.

```c++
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
```

This is in the client code, it does the same thing where it sends a message to everyone in the server.

```c++
else {
    // message to broadcast to everyone online
    chat::chat_message msg = chat::broadcast_msg(username, *result);
    // send data
    int len = sock.sendto(
        reinterpret_cast<const char*>(&msg), sizeof(chat::chat_message), 0,
        (sockaddr*)&server_address, sizeof(server_address));
}
```

### 3. List of Users

Users can see a list of online user that updates instantly.

```c++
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
```

Here is the client code:

```c++
case chat::LIST: {
    DEBUG("Received LIST from GUI\n");
    
    chat::chat_message list_msg = chat::list_msg();

    sock.sendto(reinterpret_cast<const char*>(&list_msg), sizeof(chat::chat_message), 0,
                (sockaddr*)&server_address, sizeof(server_address));
    
    break;
}
```

### 4. Direct Messages

Users can send private messages to the user of choice from the list of online users.

Here is the server code:

```c++
void handle_directmessage(
    online_users& online_users, std::string username, std::string message,
    struct sockaddr_in& client_address, uwe::socket& sock, bool& exit_loop) {
    
    std::string sender_user; // variable to store the message of the sender username
    bool sender_found = false;123; // flag to indicate if the sender was found in the map of users (online_users)

    // Iterate through the list of online users to find the sender based on their network address
    for (const auto& user : online_users) {
        // Compare client's network address and port with those stored in online_users
        if (user.second->sin_port == client_address.sin_port && user.second->sin_addr.s_addr == client_address.sin_addr.s_addr) {
            sender_user = user.first; // assigning the sender's username to the variable sender_user
            sender_found = true; // set flag to true
            break; // exit loop after finding the sender
        }
    }

    // if the sender was not found send back a debug to the server indicating that
    if (!sender_found) {
        DEBUG("Sender not found based on client address\n");
    }

    // log receiving a direct message to the server
    DEBUG("Received directmessage to %s\n", sender_user.c_str());

    // handle sending direct message
    // find the recipient user in the map of online users
    auto search = online_users.find(username);
    if (search != online_users.end()) {

        // log finding the user to the server
        DEBUG("found user dm\n");

        // create a direct message object
        auto dm_msg = chat::dm_msg(sender_user, message);

        // send the direct message to the recipient
        int send_result = sock.sendto(
            reinterpret_cast<const char*>(&dm_msg), sizeof(chat::chat_message), 0,
            (sockaddr*)search->second, sizeof(struct sockaddr_in));

        // check if sending the message was successful
        if (send_result < 0) {
            // log an error otherwise, to the server
            DEBUG("Error sending direct message from %s to %s\n", sender_user.c_str(), username.c_str());
        }
    } else { // if user (recipient) is not found

        // log an user not found to the server
        DEBUG("User %s not found for direct message\n", username.c_str());

        // create a error message object
        auto msg = chat::error_msg(ERR_UNKNOWN_USERNAME);

        // send the error message to the user trying to send the direct message
        int len = sock.sendto(
            reinterpret_cast<const char*>(&msg), sizeof(chat::chat_message), 0,
            (sockaddr*)&client_address, sizeof(struct sockaddr_in));

        // call the error handle
        handle_error(ERR_UNKNOWN_USERNAME, client_address, sock, exit_loop); 
    }
}
```

Here in the client code it is considered to be the defualt part of the switch case statment:

```c++
default: {
    // the default case is that the command is a username for DM
    // <username> : message
    if (cmds.size() == 2) {
        // DEBUG("Received message from GUI\n");

        // extract the recipient username and the message
        std::string targetUsername = cmds[0];
        std::string dmMessage = cmds[1];

        // create direct message object
        auto dm = chat::dm_msg(targetUsername, dmMessage);

        // send the direct message to the server
        int sendResult = sock.sendto(
            reinterpret_cast<const char*>(&dm), sizeof(chat::chat_message), 0,
            (sockaddr*)&server_address, sizeof(server_address));
    }
    break;
}
```

### 5. Groups Creation

Users can also create private groups to chat through them, I added lines of code in the chat header file named `chat_ex1.hpp` here is some of the code added, `chat_type` was also modified:

```c++
inline chat_message create_group(std::string groupname, std::string username) {
    chat_message msg{CREATE_GROUP, '\0', '\0'};
    memcpy(&msg.groupname_[0], groupname.c_str(), groupname.length());
    msg.groupname_[groupname.length()] = '\0';
    memcpy(&msg.username_[0], username.c_str(), username.length());
    msg.username_[username.length()] = '\0';
    return msg;
}
```

here is the handle in the server code, this is one of the main changes amongst others:

```c++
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
```

Changes were also made to the client code the main change is the switch case statment and here is what was added:

```c++
case chat::CREATE_GROUP: {
    std::string members;
    std::string groupname = cmds[1]; // This currently holds the whole string
    members = groupname;

    auto msg = chat::create_group(groupname, members);

    sock.sendto(reinterpret_cast<const char*>(&msg), sizeof(chat::chat_message), 0,
                (sockaddr*)&server_address, sizeof(server_address));

    // DEBUG("groupname: %s / members: %s\n", groupname.c_str(), members.c_str());

    break;
}
```

the basic idea behind this is the string entered by the user is sent to the server and in the server it is handled through loops streams and if statments to be decomposed to parts (substrings) that make sense. The group gets created from these parts (substrings).

### 6. Group Messages

Users can also chat through these groups they created, I added lines of code in the chat header file named `chat_ex1.hpp` here is some of the code added, `chat_type` was also modified:

```c++
inline chat_message group_message(std::string groupname, std::string message) {
    chat_message msg{GROUP_MESSAGE, '\0', '\0'};
    memcpy(&msg.username_[0], groupname.c_str(), groupname.length());
    msg.username_[groupname.length()] = '\0';
    memcpy(&msg.message_[0], message.c_str(), message.length());
    msg.message_[message.length()] = '\0';
    return msg;
}
```

here is the handle in the server code, this is one of the main changes amongst others:

```c++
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
```

Changes were also made to the client code the two main changes were the switch case statments for the GUI and the server. Here is what was added:

GUI:

```c++
case chat::GROUP_MESSAGE: {
    std::string message;
    std::string groupname = cmds[1]; // This currently holds the whole string
    message = groupname;

    auto msg = chat::group_message(groupname, message);
    
    sock.sendto(reinterpret_cast<const char*>(&msg), sizeof(chat::chat_message), 0,
                (sockaddr*)&server_address, sizeof(server_address));
    
    // DEBUG("groupname: %s / message: %s\n", groupname.c_str(), message.c_str());

    break;
}
```

Server:

```c++
case chat::GROUP_MESSAGE: {
    std::string msg{"group message("};
    msg.append((char*)(*result).username_);
    msg.append("): ");
    msg.append((char*)(*result).message_);
    chat::display_command cmd{chat::GUI_CONSOLE, msg};
    gui_tx.send(cmd);
    break;
}
```

The basic idea behind it is it replicates the direct message function but on a group scale where a for loop is essential to find all the members of the group and sends the message to them, ofcourse the message can not also be sent to the user that sent it.

### Running the commands

To send a direct message to a user you must type <username>:the message you want to send

To leave you must type leave:

To create a group you must type creategroup:<groupname>,<member1>,<member2>,... do not add a comma after the last member.

To send a message to the desired group you must type messagegroup:<groupname>,<message>

To exit and close the whole server you must type exit:

## Output

The output from running the server after clearing the packets should look like this:

```bash
DEBUG: chat_server.cpp:515:server(): Entering server loop
```

The output from running the client should look like this:

![alt text](gui1.png)

You will notice that the server debug terminal has some new things added to it and it should look like this:

```bash
DEBUG: chat_server.cpp:626:server(): handling msg type 0
DEBUG: chat_server.cpp:111:handle_join(): Received join
DEBUG: chat_server.cpp:79:handle_broadcast(): Received broadcast
DEBUG: chat_server.cpp:83:handle_broadcast(): username halasa11
DEBUG: chat_server.cpp:93:handle_broadcast(): Not sending message to self:  has joined the chat.
DEBUG: chat_server.cpp:232:handle_list(): Received list
DEBUG: chat_server.cpp:314:handle_list(): username_data = halasa11:END
```

The output from running another client terminal should look like this:

![alt text](gui2.png)

You will notice 2 things, firstly the first user will get notified of a new user joining and it should look like this:

![alt text](gui3.png)

Secondly the server debug terminal should have these new lines added to it:

```bash
DEBUG: chat_server.cpp:626:server(): handling msg type 0
DEBUG: chat_server.cpp:111:handle_join(): Received join
DEBUG: chat_server.cpp:79:handle_broadcast(): Received broadcast
DEBUG: chat_server.cpp:83:handle_broadcast(): username halasa11
DEBUG: chat_server.cpp:83:handle_broadcast(): username omar
DEBUG: chat_server.cpp:93:handle_broadcast(): Not sending message to self:  has joined the chat.
DEBUG: chat_server.cpp:232:handle_list(): Received list
DEBUG: chat_server.cpp:314:handle_list(): username_data = halasa11:omar:END
```

When sending messages it looks like this for the different users:

![alt text](gui4.png)
![alt text](gui5.png)

And this is what happens in the server debug terminal:

```bash
DEBUG: chat_server.cpp:626:server(): handling msg type 2
DEBUG: chat_server.cpp:79:handle_broadcast(): Received broadcast
DEBUG: chat_server.cpp:83:handle_broadcast(): username halasa11
DEBUG: chat_server.cpp:93:handle_broadcast(): Not sending message to self: hi
DEBUG: chat_server.cpp:83:handle_broadcast(): username omar
DEBUG: chat_server.cpp:626:server(): handling msg type 2
DEBUG: chat_server.cpp:79:handle_broadcast(): Received broadcast
DEBUG: chat_server.cpp:83:handle_broadcast(): username halasa11
DEBUG: chat_server.cpp:83:handle_broadcast(): username omar
DEBUG: chat_server.cpp:93:handle_broadcast(): Not sending message to self: hello
```

This is what sending direct messages looks like:

![alt text](gui6&7.png)

This is what happens in the server debug terminal:

```bash
DEBUG: chat_server.cpp:626:server(): handling msg type 3
DEBUG: chat_server.cpp:191:handle_directmessage(): Received directmessage to halasa11
DEBUG: chat_server.cpp:197:handle_directmessage(): found user dm
DEBUG: chat_server.cpp:626:server(): handling msg type 3
DEBUG: chat_server.cpp:191:handle_directmessage(): Received directmessage to ahmad
DEBUG: chat_server.cpp:197:handle_directmessage(): found user dm
```

This is what leave looks like:

as for the user that left the GUI closes and the terminal goes back to its normal form with this line at the end:

```bash
DEBUG: chat_client.cpp:344:main(): Time to rest
```

And this is what the other users see:

![alt text](gui8.png)

This is the server debug terminal:

```bash
DEBUG: chat_server.cpp:626:server(): handling msg type 5
DEBUG: chat_server.cpp:342:handle_leave(): Received leave
DEBUG: chat_server.cpp:352:handle_leave(): halasa11 is leaving the sever
DEBUG: chat_server.cpp:79:handle_broadcast(): Received broadcast
DEBUG: chat_server.cpp:83:handle_broadcast(): username ahmad
DEBUG: chat_server.cpp:83:handle_broadcast(): username omar
DEBUG: chat_server.cpp:83:handle_broadcast(): username zaid
```

This is what creating a group with the members being ahmad, zaid and omar looks like:

![alt text](gui9.png)

This is the server debug terminal:

```bash
DEBUG: chat_server.cpp:626:server(): handling msg type 8
DEBUG: chat_server.cpp:493:handle_creategroup(): member added to group: ahmad
DEBUG: chat_server.cpp:493:handle_creategroup(): member added to group: zaid
DEBUG: chat_server.cpp:493:handle_creategroup(): member added to group: omar
DEBUG: chat_server.cpp:501:handle_creategroup(): Group test3 created with 3 members
DEBUG: chat_server.cpp:79:handle_broadcast(): Received broadcast
DEBUG: chat_server.cpp:83:handle_broadcast(): username ahmad
DEBUG: chat_server.cpp:93:handle_broadcast(): Not sending message to self: has created group: test3
DEBUG: chat_server.cpp:83:handle_broadcast(): username halasa11
DEBUG: chat_server.cpp:83:handle_broadcast(): username omar
DEBUG: chat_server.cpp:83:handle_broadcast(): username zaid
DEBUG: chat_server.cpp:506:handle_creategroup(): group created test3
```

This what sending messages on the group looks like:

![alt text](gui10.png)

This is what the server debug terminal looks like:

```bash
DEBUG: chat_server.cpp:626:server(): handling msg type 9
DEBUG: chat_server.cpp:541:handle_messagegroup(): group found
DEBUG: chat_server.cpp:550:handle_messagegroup(): message sent to zaid
DEBUG: chat_server.cpp:550:handle_messagegroup(): message sent to omar
```

When exit is run, the same message that appears for leave appears for exit which is:

```bash
DEBUG: chat_client.cpp:344:main(): Time to rest
```
And here is what it looks like:

![alt text](gui11.png)

And the server run in the terminal closes with these as the last messages:

```bash
DEBUG: chat_server.cpp:626:server(): handling msg type 7
DEBUG: chat_server.cpp:413:handle_exit(): Received exit
```

## Notes to consider

the last part of the groups mechanism needs some tweeking as I did not have enough time to fix it completely, the main things are the user sending the message to the group dose not appear, it should appear next to the groupname and the person outside the group can send a message to the group which should not happen. In conclusion this project is a versatile chat application enabling real-time communication via a central server. It features user management, broadcast, direct messaging, and group chats, built on C++17 and Make. Despite minor tweaks needed for group messaging, it offers a robust platform for interactive communication, emphasizing privacy and community engagement.