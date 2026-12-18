#ifndef OPCUA_CLIENT_H
#define OPCUA_CLIENT_H

#include <QObject>
#include <QTimer>
#include <QVector>
#include <QSet>

#include "open62541.h"

class PluginOPCUA;

/// One server variable linked to a RoboDK station parameter
struct OpcuaTag {
    /// Node identifier on the server (owned copy)
    UA_NodeId NodeId;

    /// Station parameter name (browse name without any prefix such as "GVL.")
    QString Name;

    /// Access rights published by the server (AccessLevel attribute)
    bool CanRead;
    bool CanWrite;

    /// Data type of the variable on the server (used to convert values before writing)
    const UA_DataType *Type;

    /// Last value exchanged with the server (read from it or written to it)
    QString LastValue;
};

class opcua_client : public QObject
{
    Q_OBJECT

public:
    explicit opcua_client(PluginOPCUA *plugin);
    ~opcua_client();

public:
    /// Start the OPC-UA Client
    void Start();

    /// Stop the OPC-UA Client
    void Stop();

    /// Retrieve the status of the OPC-UA server
    QString Status();

    /// Show the list of OPC-UA end points
    QStringList ListEndpoints();

public slots:
    /// Use the OPC-UA client to connect to the server and synchronize the server variables with the RoboDK station parameters
    int Browse(bool close_connection = false);

private:
    /// Browse the address space recursively from the Objects folder and build the list of variables (tags)
    void DiscoverTags();

    /// Browse one node recursively (helper for DiscoverTags)
    void BrowseNode(const UA_NodeId &node, int depth, QSet<QString> &visited, QSet<QString> &names);

    /// Add a variable node to the list of tags if it is a supported scalar variable
    void AddTag(const UA_NodeId &node, const QString &name, QSet<QString> &names);

    /// Write to the server the variables that changed in RoboDK (only variables with write access)
    bool WriteChangedTags();

    /// Read from the server the variables with read access and update the station parameters
    bool ReadTags();

    /// Free the list of tags
    void ClearTags();

    /// Close the connection and free the client
    void Disconnect();

public:
    /// End Point URL: It contains the IP and port (for example: "opc.tcp://localhost:4840")
    QString EndpointUrl;
    QString username;
    QString password;

    /// Start the OPC-UA client on startup
    bool AutoStart;
    bool KeepConnected;

    /// Timer to update variables from the server
    QTimer BrowseServer;

public:

    /// Pointer to the RoboDK plugin interface
    PluginOPCUA *pPlugin;

private:
    /// Variables found on the server
    QVector<OpcuaTag> Tags;

};

#endif // OPCUA_CLIENT_H
