#include "opcua_client.h"


#include "pluginopcua.h"
#include "robodktypes.h"
#include "irobodk.h"
#include "iitem.h"

#include "robodktools.h"
#include "opcua_tools.h"

#include <QObject>
#include <QTimer>
#include <QAction>

// Hold the pointer to the last client connection
static UA_Client *client = nullptr;

// Maximum depth when browsing the server address space
static const int MAX_BROWSE_DEPTH = 12;


//-------------------------------------------------------------------------
// Helpers

/// Unique text key for a node identifier (used to avoid browsing a node twice)
static QString NodeIdKey(const UA_NodeId &id){
    QString key = QString::number(id.namespaceIndex) + ";";
    switch (id.identifierType) {
    case UA_NODEIDTYPE_NUMERIC:
        return key + "i=" + QString::number(id.identifier.numeric);
    case UA_NODEIDTYPE_STRING:
        return key + "s=" + QString::fromUtf8((const char*)id.identifier.string.data, (int)id.identifier.string.length);
    case UA_NODEIDTYPE_BYTESTRING:
        return key + "b=" + QByteArray((const char*)id.identifier.byteString.data, (int)id.identifier.byteString.length).toHex();
    case UA_NODEIDTYPE_GUID:
        return key + "g=" + QByteArray((const char*)&id.identifier.guid, sizeof(UA_Guid)).toHex();
    }
    return key;
}

static QString UaStr(const UA_String &s){
    return QString::fromUtf8((const char*)s.data, (int)s.length);
}

/// Scalar data types that can be exchanged with RoboDK station parameters
static bool IsSupportedType(const UA_DataType *type){
    return type == &UA_TYPES[UA_TYPES_BOOLEAN]
        || type == &UA_TYPES[UA_TYPES_SBYTE]  || type == &UA_TYPES[UA_TYPES_BYTE]
        || type == &UA_TYPES[UA_TYPES_INT16]  || type == &UA_TYPES[UA_TYPES_UINT16]
        || type == &UA_TYPES[UA_TYPES_INT32]  || type == &UA_TYPES[UA_TYPES_UINT32]
        || type == &UA_TYPES[UA_TYPES_INT64]  || type == &UA_TYPES[UA_TYPES_UINT64]
        || type == &UA_TYPES[UA_TYPES_FLOAT]  || type == &UA_TYPES[UA_TYPES_DOUBLE]
        || type == &UA_TYPES[UA_TYPES_STRING] || type == &UA_TYPES[UA_TYPES_DATETIME];
}

/// Convert a scalar OPC-UA value to the text stored in the station parameter
static bool VariantToString(const UA_Variant *v, QString &str){
    if (v == nullptr || v->type == nullptr || v->data == nullptr || !UA_Variant_isScalar(v)){
        return false;
    }
    const UA_DataType *t = v->type;
    if (t == &UA_TYPES[UA_TYPES_BOOLEAN]) { str = *(UA_Boolean*)v->data ? "1" : "0"; }
    else if (t == &UA_TYPES[UA_TYPES_SBYTE])  { str = QString::number(*(UA_SByte*)v->data); }
    else if (t == &UA_TYPES[UA_TYPES_BYTE])   { str = QString::number(*(UA_Byte*)v->data); }
    else if (t == &UA_TYPES[UA_TYPES_INT16])  { str = QString::number(*(UA_Int16*)v->data); }
    else if (t == &UA_TYPES[UA_TYPES_UINT16]) { str = QString::number(*(UA_UInt16*)v->data); }
    else if (t == &UA_TYPES[UA_TYPES_INT32])  { str = QString::number(*(UA_Int32*)v->data); }
    else if (t == &UA_TYPES[UA_TYPES_UINT32]) { str = QString::number(*(UA_UInt32*)v->data); }
    else if (t == &UA_TYPES[UA_TYPES_INT64])  { str = QString::number(*(UA_Int64*)v->data); }
    else if (t == &UA_TYPES[UA_TYPES_UINT64]) { str = QString::number(*(UA_UInt64*)v->data); }
    else if (t == &UA_TYPES[UA_TYPES_FLOAT])  { str = QString::number((double)*(UA_Float*)v->data, 'g', 7); }
    else if (t == &UA_TYPES[UA_TYPES_DOUBLE]) { str = QString::number(*(UA_Double*)v->data, 'g', 15); }
    else if (t == &UA_TYPES[UA_TYPES_STRING]) { str = UaStr(*(UA_String*)v->data); }
    else if (t == &UA_TYPES[UA_TYPES_DATETIME]) {
        UA_String s = UA_DateTime_toString(*(UA_DateTime*)v->data);
        str = UaStr(s);
        UA_String_deleteMembers(&s);
    } else {
        return false;
    }
    return true;
}

/// Convert the text of a station parameter to an OPC-UA value of the given type
static bool StringToVariant(const QString &text, const UA_DataType *type, UA_Variant *v){
    const QString s = text.trimmed();
    bool ok = false;

    if (type == &UA_TYPES[UA_TYPES_BOOLEAN]){
        UA_Boolean b;
        if (s.compare("true", Qt::CaseInsensitive) == 0 || s.compare("on", Qt::CaseInsensitive) == 0){
            b = true;
        } else if (s.compare("false", Qt::CaseInsensitive) == 0 || s.compare("off", Qt::CaseInsensitive) == 0 || s.isEmpty()){
            b = false;
        } else {
            double d = s.toDouble(&ok);
            if (!ok) return false;
            b = d != 0.0;
        }
        UA_Variant_setScalarCopy(v, &b, type);
        return true;
    }
    if (type == &UA_TYPES[UA_TYPES_FLOAT]){
        UA_Float f = (UA_Float)s.toDouble(&ok);
        if (!ok) return false;
        UA_Variant_setScalarCopy(v, &f, type);
        return true;
    }
    if (type == &UA_TYPES[UA_TYPES_DOUBLE]){
        UA_Double d = s.toDouble(&ok);
        if (!ok) return false;
        UA_Variant_setScalarCopy(v, &d, type);
        return true;
    }
    if (type == &UA_TYPES[UA_TYPES_STRING]){
        QByteArray utf8 = text.toUtf8();
        UA_String str;
        str.length = (size_t)utf8.size();
        str.data = (UA_Byte*)utf8.data();
        UA_Variant_setScalarCopy(v, &str, type); // deep copy: utf8 can be released
        return true;
    }

    // Integer types: accept "12" and also "12.0"
    bool okI = false, okU = false;
    qlonglong i = s.toLongLong(&okI);
    qulonglong u = s.toULongLong(&okU);
    if (!okI && !okU){
        double d = s.toDouble(&ok);
        if (!ok || d < -9.2e18 || d > 9.2e18 || d != (double)(qlonglong)d) return false;
        i = (qlonglong)d;
        okI = true;
    }
    if (!okI){
        // larger than INT64 max: only valid for UINT64
        if (type != &UA_TYPES[UA_TYPES_UINT64]) return false;
        UA_UInt64 val = u;
        UA_Variant_setScalarCopy(v, &val, type);
        return true;
    }

#define RDK_SET_INT(UATYPE, CTYPE, MINV, MAXV) \
    if (type == &UA_TYPES[UATYPE]) { \
        if (i < (qlonglong)(MINV) || i > (qlonglong)(MAXV)) return false; \
        CTYPE val = (CTYPE)i; \
        UA_Variant_setScalarCopy(v, &val, type); \
        return true; \
    }

    RDK_SET_INT(UA_TYPES_SBYTE,  UA_SByte,  -128, 127)
    RDK_SET_INT(UA_TYPES_BYTE,   UA_Byte,   0, 255)
    RDK_SET_INT(UA_TYPES_INT16,  UA_Int16,  -32768, 32767)
    RDK_SET_INT(UA_TYPES_UINT16, UA_UInt16, 0, 65535)
    RDK_SET_INT(UA_TYPES_INT32,  UA_Int32,  INT32_MIN, INT32_MAX)
    RDK_SET_INT(UA_TYPES_UINT32, UA_UInt32, 0, UINT32_MAX)
    RDK_SET_INT(UA_TYPES_INT64,  UA_Int64,  INT64_MIN, INT64_MAX)
    RDK_SET_INT(UA_TYPES_UINT64, UA_UInt64, 0, INT64_MAX)
#undef RDK_SET_INT

    // DateTime and other types are not writable from RoboDK
    return false;
}

/// Default value of a station parameter created for a variable that RoboDK writes
static QString DefaultValue(const UA_DataType *type){
    if (type == &UA_TYPES[UA_TYPES_STRING] || type == &UA_TYPES[UA_TYPES_DATETIME]){
        return "";
    }
    return "0";
}


//-------------------------------------------------------------------------

opcua_client::opcua_client(PluginOPCUA *plugin) : QObject(NULL){
    pPlugin = plugin;

    // Set default endpoint URL
    EndpointUrl = "opc.tcp://localhost:4840";
    AutoStart = false;
    KeepConnected = true;
    username = "";
    password = "";


    // set interval to retrieve nodes (in milliseconds)
    BrowseServer.setInterval(100);
    connect(&BrowseServer, SIGNAL(timeout()), this, SLOT(Browse()));

}
opcua_client::~opcua_client(){
    pPlugin = nullptr; // prevent using the plugin interface when we are closing the plugin
    Stop();
}

void opcua_client::Start(){
    if (KeepConnected){
        // start timer if we want to remain connected
        BrowseServer.start();

        // change button status
        pPlugin->action_StartClient->setChecked(true);
    } else {
        // Run a quick browse and close connection
        BrowseServer.stop();
        int status = Browse(true);
        bool success = status == 0;
        Q_UNUSED(success)

        // change button status
        pPlugin->action_StartClient->setChecked(false);
    }
}
void opcua_client::Stop(){
    // disconnect and delete client
    if (pPlugin != nullptr){
        pPlugin->action_StartClient->setChecked(false);
    }

    BrowseServer.stop();

    // clear data
    Disconnect();
}

void opcua_client::Disconnect(){
    if (client != nullptr) {
        UA_Client_disconnect(client);
        UA_Client_delete(client);
        client = nullptr;
    }
    ClearTags();
}

void opcua_client::ClearTags(){
    for (OpcuaTag &tag : Tags){
        UA_NodeId_deleteMembers(&tag.NodeId);
    }
    Tags.clear();
}

QString opcua_client::Status(){
    return "";
}

// Retrieve the list of end points
QStringList opcua_client::ListEndpoints(){
    UA_Client *client = UA_Client_new(UA_ClientConfig_standard);
    QStringList endpoints;

    /* Listing endpoints */
    UA_EndpointDescription* endpointArray = NULL;
    size_t endpointArraySize = 0;
    UA_StatusCode retval = UA_Client_getEndpoints(client, EndpointUrl.toUtf8().constData(), &endpointArraySize, &endpointArray);
    if(retval != UA_STATUSCODE_GOOD) {
        UA_Array_delete(endpointArray, endpointArraySize, &UA_TYPES[UA_TYPES_ENDPOINTDESCRIPTION]);
        UA_Client_delete(client);
        pPlugin->LogAdd(tr("Can't connect to end point"));
        return endpoints;
    }
    // A server publishes one endpoint per URL and security mode. This client only connects without security
    // (SecurityPolicy None), so only list those endpoints, once per URL
    int nSecured = 0;
    for(size_t i=0;i<endpointArraySize;i++) {
        QString endpoint_i = QString::fromUtf8((const char*)endpointArray[i].endpointUrl.data, (int)endpointArray[i].endpointUrl.length);
        if (endpointArray[i].securityMode != UA_MESSAGESECURITYMODE_NONE){
            nSecured++;
            continue;
        }
        if (!endpoints.contains(endpoint_i)){
            endpoints.append(endpoint_i);
            pPlugin->LogAdd(tr("Found Endpoint URL: ") + endpoint_i);
        }
    }
    pPlugin->LogAdd(tr("Found %1 endpoints without security, %2 secured endpoints ignored (not supported by this client)").arg(endpoints.length()).arg(nSecured));
    if (endpoints.isEmpty() && nSecured > 0){
        pPlugin->LogAdd(tr("The server only offers secured endpoints: enable SecurityPolicy None on the server to connect"));
    }
    UA_Array_delete(endpointArray, endpointArraySize, &UA_TYPES[UA_TYPES_ENDPOINTDESCRIPTION]);

    UA_Client_disconnect(client);
    UA_Client_delete(client);
    return endpoints;
}


//-------------------------------------------------------------------------
// Discovery of the server variables

void opcua_client::DiscoverTags(){
    ClearTags();
    QSet<QString> visited;
    QSet<QString> names;
    BrowseNode(UA_NODEID_NUMERIC(0, UA_NS0ID_OBJECTSFOLDER), 0, visited, names);

    int nRead = 0, nWrite = 0, nReadWrite = 0;
    for (const OpcuaTag &tag : Tags){
        if (tag.CanRead && tag.CanWrite) nReadWrite++;
        else if (tag.CanWrite) nWrite++;
        else nRead++;
    }
    pPlugin->LogAdd(tr("Found %1 server variables: %2 read, %3 write, %4 read/write")
                    .arg(Tags.size()).arg(nRead).arg(nWrite).arg(nReadWrite));
}

void opcua_client::BrowseNode(const UA_NodeId &node, int depth, QSet<QString> &visited, QSet<QString> &names){
    if (depth > MAX_BROWSE_DEPTH){
        return;
    }

    // Child reference found while browsing (copied so that the response can be released before recursing)
    struct Child {
        UA_NodeId id;
        QString name;
        UA_NodeClass nodeClass;
    };
    QVector<Child> children;

    UA_BrowseRequest request;
    UA_BrowseRequest_init(&request);
    request.requestedMaxReferencesPerNode = 0;
    request.nodesToBrowse = UA_BrowseDescription_new();
    request.nodesToBrowseSize = 1;
    UA_NodeId_copy(&node, &request.nodesToBrowse[0].nodeId);
    request.nodesToBrowse[0].browseDirection = UA_BROWSEDIRECTION_FORWARD;
    request.nodesToBrowse[0].referenceTypeId = UA_NODEID_NUMERIC(0, UA_NS0ID_HIERARCHICALREFERENCES);
    request.nodesToBrowse[0].includeSubtypes = true;
    request.nodesToBrowse[0].nodeClassMask = UA_NODECLASS_OBJECT | UA_NODECLASS_VARIABLE;
    request.nodesToBrowse[0].resultMask = UA_BROWSERESULTMASK_ALL;

    UA_BrowseResponse response = UA_Client_Service_browse(client, request);
    UA_BrowseRequest_deleteMembers(&request);

    UA_ByteString continuation = UA_BYTESTRING_NULL;
    UA_BrowseResult *results = response.results;
    size_t resultsSize = response.resultsSize;
    bool ok = response.responseHeader.serviceResult == UA_STATUSCODE_GOOD;

    UA_BrowseNextResponse nextResponse;
    UA_BrowseNextResponse_init(&nextResponse);
    bool usingNext = false;

    while (ok && resultsSize > 0 && results[0].statusCode == UA_STATUSCODE_GOOD){
        const UA_BrowseResult &res = results[0];
        for (size_t i = 0; i < res.referencesSize; i++){
            const UA_ReferenceDescription &ref = res.references[i];

            // Properties hold metadata (serial number, engineering units...), not process values
            if (ref.referenceTypeId.namespaceIndex == 0 && ref.referenceTypeId.identifierType == UA_NODEIDTYPE_NUMERIC
                    && ref.referenceTypeId.identifier.numeric == UA_NS0ID_HASPROPERTY){
                continue;
            }
            // Skip the standard nodes (Server object, diagnostics, ...)
            if (ref.nodeId.nodeId.namespaceIndex == 0){
                continue;
            }
            QString key = NodeIdKey(ref.nodeId.nodeId);
            if (visited.contains(key)){
                continue;
            }
            visited.insert(key);

            Child child;
            UA_NodeId_copy(&ref.nodeId.nodeId, &child.id);
            child.name = UaStr(ref.browseName.name);
            child.nodeClass = ref.nodeClass;
            children.append(child);
        }

        // Continue browsing if the server returned the references in several parts
        if (res.continuationPoint.length == 0){
            break;
        }
        UA_ByteString_deleteMembers(&continuation);
        UA_ByteString_copy(&res.continuationPoint, &continuation);

        UA_BrowseNextRequest nextRequest;
        UA_BrowseNextRequest_init(&nextRequest);
        nextRequest.releaseContinuationPoints = false;
        nextRequest.continuationPoints = &continuation;
        nextRequest.continuationPointsSize = 1;
        UA_BrowseNextResponse_deleteMembers(&nextResponse);
        nextResponse = UA_Client_Service_browseNext(client, nextRequest);
        usingNext = true;
        results = nextResponse.results;
        resultsSize = nextResponse.resultsSize;
        ok = nextResponse.responseHeader.serviceResult == UA_STATUSCODE_GOOD;
    }
    UA_ByteString_deleteMembers(&continuation);
    if (usingNext){
        UA_BrowseNextResponse_deleteMembers(&nextResponse);
    }
    UA_BrowseResponse_deleteMembers(&response);

    // Register variables and browse deeper (structures have member variables, folders have children)
    for (Child &child : children){
        if (child.nodeClass == UA_NODECLASS_VARIABLE){
            AddTag(child.id, child.name, names);
        }
        BrowseNode(child.id, depth + 1, visited, names);
        UA_NodeId_deleteMembers(&child.id);
    }
}

void opcua_client::AddTag(const UA_NodeId &node, const QString &browseName, QSet<QString> &names){
    // Station parameter name: remove any prefix such as "GVL."
    QString name = browseName.mid(browseName.lastIndexOf('.') + 1);
    if (name.isEmpty()){
        return;
    }
    // important: skip reserved variables used by the RoboDK server to update other parameters
    if (name == "StationParameter" || name == "StationValue"){
        return;
    }

    // Only scalar variables of simple types are exchanged (arrays and structures are skipped)
    UA_Int32 valueRank = -1;
    if (UA_Client_readValueRankAttribute(client, node, &valueRank) == UA_STATUSCODE_GOOD && valueRank > 0){
        return;
    }
    UA_NodeId dataTypeId;
    UA_NodeId_init(&dataTypeId);
    if (UA_Client_readDataTypeAttribute(client, node, &dataTypeId) != UA_STATUSCODE_GOOD){
        return;
    }
    const UA_DataType *type = UA_findDataType(&dataTypeId);
    UA_NodeId_deleteMembers(&dataTypeId);
    if (!IsSupportedType(type)){
        return;
    }

    // Access rights for this session (for example, as set in the CODESYS symbol configuration)
    UA_Byte access = 0;
    if (UA_Client_readUserAccessLevelAttribute(client, node, &access) != UA_STATUSCODE_GOOD){
        if (UA_Client_readAccessLevelAttribute(client, node, &access) != UA_STATUSCODE_GOOD){
            return;
        }
    }
    bool canRead = (access & UA_ACCESSLEVELMASK_READ) != 0;
    bool canWrite = (access & UA_ACCESSLEVELMASK_WRITE) != 0;
    if (!canRead && !canWrite){
        return;
    }

    // Names must be unique: it is up to the PLC programmer to avoid duplicates
    if (names.contains(name)){
        pPlugin->LogAdd(tr("  Warning: variable name %1 is used more than once on the server. Only the first one is linked (%2 ignored)")
                        .arg(name).arg(NodeIdKey(node)));
        return;
    }
    names.insert(name);

    OpcuaTag tag;
    UA_NodeId_copy(&node, &tag.NodeId);
    tag.Name = name;
    tag.CanRead = canRead;
    tag.CanWrite = canWrite;
    tag.Type = type;

    if (canWrite){
        // Create the station parameter if it does not exist yet
        QString current = pPlugin->RDK->getParam(name);
        if (current.isEmpty() && !DefaultValue(type).isEmpty()){
            current = DefaultValue(type);
            pPlugin->RDK->setParam(name, current);
        }
        // The value in RoboDK at connection time is the reference: nothing is written until it changes
        tag.LastValue = current;
    }
    Tags.append(tag);
}


//-------------------------------------------------------------------------
// Synchronization of the variables

bool opcua_client::WriteChangedTags(){
    for (OpcuaTag &tag : Tags){
        if (!tag.CanWrite){
            continue;
        }
        QString current = pPlugin->RDK->getParam(tag.Name);
        if (current == tag.LastValue){
            continue;
        }

        // Remember the value even if it fails, so that the error is reported only once
        tag.LastValue = current;

        UA_Variant value;
        UA_Variant_init(&value);
        if (!StringToVariant(current, tag.Type, &value)){
            pPlugin->LogAdd(tr("  Can't write %1: invalid value '%2' for type %3").arg(tag.Name).arg(current).arg(tag.Type->typeName));
            continue;
        }
        UA_StatusCode status = UA_Client_writeValueAttribute(client, tag.NodeId, &value);
        UA_Variant_deleteMembers(&value);

        if (status == UA_STATUSCODE_BADCONNECTIONCLOSED || status == UA_STATUSCODE_BADSERVERNOTCONNECTED
                || status == UA_STATUSCODE_BADSECURECHANNELCLOSED || status == UA_STATUSCODE_BADTIMEOUT){
            return false;
        }
        if (status != UA_STATUSCODE_GOOD){
            pPlugin->LogAdd(tr("  Can't write %1 = %2: %3").arg(tag.Name).arg(current).arg(UA_StatusCode_name(status)));
        }
    }
    return true;
}

bool opcua_client::ReadTags(){
    QVector<int> indexes;
    for (int i = 0; i < Tags.size(); i++){
        if (Tags[i].CanRead){
            indexes.append(i);
        }
    }
    if (indexes.isEmpty()){
        return true;
    }

    // Read all variables with a single request
    UA_ReadRequest request;
    UA_ReadRequest_init(&request);
    request.nodesToRead = (UA_ReadValueId*)UA_Array_new((size_t)indexes.size(), &UA_TYPES[UA_TYPES_READVALUEID]);
    request.nodesToReadSize = (size_t)indexes.size();
    for (int k = 0; k < indexes.size(); k++){
        UA_NodeId_copy(&Tags[indexes[k]].NodeId, &request.nodesToRead[k].nodeId);
        request.nodesToRead[k].attributeId = UA_ATTRIBUTEID_VALUE;
    }
    UA_ReadResponse response = UA_Client_Service_read(client, request);
    UA_ReadRequest_deleteMembers(&request);

    bool ok = response.responseHeader.serviceResult == UA_STATUSCODE_GOOD
            && response.resultsSize == (size_t)indexes.size();
    if (!ok){
        UA_StatusCode status = response.responseHeader.serviceResult;
        pPlugin->LogAdd(tr("Reading the server variables failed: %1").arg(UA_StatusCode_name(status != UA_STATUSCODE_GOOD ? status : UA_STATUSCODE_BADUNEXPECTEDERROR)));
    } else {
        int nBad = 0;
        UA_StatusCode lastBad = UA_STATUSCODE_GOOD;
        for (int k = 0; k < indexes.size(); k++){
            OpcuaTag &tag = Tags[indexes[k]];
            const UA_DataValue &dv = response.results[k];
            if (dv.hasStatus && dv.status != UA_STATUSCODE_GOOD){
                nBad++;
                lastBad = dv.status;
                continue;
            }
            QString value;
            if (!dv.hasValue || !VariantToString(&dv.value, value)){
                continue;
            }
            tag.LastValue = value;
            // Create the station parameter if needed, or update it only when the value changed
            if (pPlugin->RDK->getParam(tag.Name) != value){
                pPlugin->RDK->setParam(tag.Name, value);
            }
        }
        // The server answers but none of the variables is available (for example, the PLC application is
        // stopped or was replaced): consider that the server is not usable anymore
        if (nBad == indexes.size()){
            pPlugin->LogAdd(tr("None of the server variables can be read: %1").arg(UA_StatusCode_name(lastBad)));
            ok = false;
        }
    }
    UA_ReadResponse_deleteMembers(&response);
    return ok;
}

int opcua_client::Browse(bool close_connection){
    UA_StatusCode statusCode;
    bool just_connected = false;
    if (client == nullptr){
        client = UA_Client_new(UA_ClientConfig_standard);
        // Connect to a server
        // anonymous connect would be: retval = UA_Client_connect(client, "opc.tcp://localhost:4840");
        // retval = UA_Client_connect_username(client, "opc.tcp://localhost:4840", "user1", "password");
        pPlugin->ShowMessage(tr("Connecting to OPC-UA server %1").arg(EndpointUrl));
        if (username.isEmpty()) {
            statusCode = UA_Client_connect(client, EndpointUrl.toUtf8().constData());
        } else {
            statusCode = UA_Client_connect_username(client, EndpointUrl.toUtf8().constData(), username.toUtf8(),password.toUtf8());
        }

        if(statusCode != UA_STATUSCODE_GOOD) {
            UA_Client_delete(client);
            client = nullptr;
            const UA_StatusCodeDescription *statusDesc = UA_StatusCode_description(statusCode);
            pPlugin->ShowMessage(tr("Connecting to OPC-UA server failed. Reason: %1").arg(statusDesc->explanation));

            // stop timer to prevent reconnection attempt
            Stop();
            return (int)statusCode;
        }
        just_connected = true;

        // Find the server variables once per connection
        DiscoverTags();
    }

    // Send the values changed in RoboDK, then read the values from the server
    bool ok = WriteChangedTags() && ReadTags();
    if (!ok) {
        // Stop the client (timer, connection and button status) so that the user sees that the connection is lost
        Stop();
        pPlugin->ShowMessage(tr("Unable to retrieve server nodes. Connection to the OPC-UA server lost."));
        return (int)UA_STATUSCODE_BADCONNECTIONCLOSED;
    }

    if (just_connected){
        pPlugin->RDK->ShowMessage(tr("Server variables retrieved. Right click the station item and select 'Station parameters' to see the variables"), false);
    }

    if (close_connection){
        pPlugin->RDK->ShowMessage(tr("OPC-UA nodes updated as station variables. Connection closed."), false);
        // Disconnect from server and free memory
        Disconnect();
    }
    return 0;
}
