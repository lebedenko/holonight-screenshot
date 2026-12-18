#include <dbus/dbus.h>
#include <stdio.h>

int main(void) {
  DBusError error = DBUS_ERROR_INIT;
  DBusConnection* connection = dbus_bus_get_private(DBUS_BUS_SESSION, &error);
  if (!connection) {
    fprintf(stderr, "Private session bus: %s\n", error.message);
    dbus_error_free(&error);
    return 1;
  }

  dbus_connection_set_exit_on_disconnect(connection, FALSE);
  dbus_connection_close(connection);
  while (dbus_connection_dispatch(connection) == DBUS_DISPATCH_DATA_REMAINS) {
  }
  dbus_connection_unref(connection);
  return 0;
}
