#include "Network/Registry.hpp"
#include "Network/Session.hpp"
#include <cassert>
#include <iostream>

using namespace std;

void testRegistryAddRemove()
{
    asio::io_context io;
    ClientRegistry registry;

    auto socket1 = std::make_shared<asio::ip::tcp::socket>(io);
    auto socket2 = std::make_shared<asio::ip::tcp::socket>(io);

    auto session1 = registry.add(socket1);
    auto session2 = registry.add(socket2);

    assert(registry.size() == 2);
    assert(session1->getId() != session2->getId());
    assert(registry.get(session1->getId()) == session1);

    registry.remove(session1->getId());
    assert(registry.size() == 1);
    assert(registry.get(session1->getId()) == nullptr);

    cout << "testRegistryAddRemove passed!" << endl;
}

void testSessionStateAndUsername()
{
    asio::io_context io;
    ClientRegistry registry;

    auto socket = std::make_shared<asio::ip::tcp::socket>(io);
    auto session = registry.add(socket);

    assert(session->getState() == ConnectionState::UNAUTHENTICATED);
    assert(!session->isAuthenticated());
    assert(!registry.isUsernameLoggedIn("alice"));

    session->setUsername("alice");
    session->setState(ConnectionState::AUTHENTICATED);

    assert(session->isAuthenticated());
    assert(registry.isUsernameLoggedIn("alice"));
    assert(!registry.isUsernameLoggedIn("bob"));

    session->setState(ConnectionState::TERMINATED);
    assert(session->getState() == ConnectionState::TERMINATED);

    cout << "testSessionStateAndUsername passed!" << endl;
}

int main()
{
    testRegistryAddRemove();
    testSessionStateAndUsername();

    cout << "All Registry tests passed!" << endl;
    return 0;
}
