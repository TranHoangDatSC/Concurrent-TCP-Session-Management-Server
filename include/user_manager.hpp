#include <unordered_map>
#include <mutex>
#include <string>

class User {
private:
    std::string username_;
    std::string password_;

public:
    explicit User(
        const std::string& username,
        const std::string& password
    );

    ~User() noexcept = default;

    std::string getUsername() const;
    bool verifyPassword(const std::string& input_password) const;
};

class UserManager {
private:
    std::unordered_map<std::string, User> users_;
    std::mutex mutex_;

public:
    explicit UserManager() = default;
    ~UserManager();

    bool registerUser(const std::string& username, const std::string& password);
    bool authenticate(const std::string& username, const std::string& password);
    bool userExists(const std::string& username);
};
