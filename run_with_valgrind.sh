#!/bin/bash

EVENT_NOEPOLL=1 valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes build/src/bin/dbcproxy
