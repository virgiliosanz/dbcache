# About



# Build

## Debian based 

Install the following dependencies

- tools:
  $ sudo apt-get install cmake build-essential

See the Makefile and choose the build you want to create, then type:

  $ make

# Run It

Run the proxy and the webconsole with:

  $ make run

both binaries will read the config at etc/pgsql.lua. Right now with PostreSQL as DB, the console with be exposed
on every net interface at 9999 port.

Do:

  $ make stop

To kill dbproxy and dbwebconsole.

# Testing


# References

https://cast.ai/database-optimization/
https://www.embedded.com/seventeen-steps-to-safer-c-code
http://c.learncodethehardway.org/book/

