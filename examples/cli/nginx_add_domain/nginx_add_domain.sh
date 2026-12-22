#!/bin/sh
# libxmq - Copyright 2026 Fredrik Öhrström (spdx: MIT)
#
# Add a server block for a new domain to an nginx configuration with xmq.
#
# :ixml:conf/nginx parses nginx.conf with the nginx grammar of the library into a tree,
# add-domain.xslq appends a server block to http (unless the domain is already there)
# and :xsl:conf/to-nginx writes the tree as nginx configuration again. Comments and
# directives are kept, blank lines are not.
#
# Usage: ./nginx_add_domain.sh [xmq]

XMQ=${1:-xmq}

# The tree that the nginx grammar gives.
"$XMQ" :ixml:conf/nginx nginx.conf

# Add two.example.com.
"$XMQ" :ixml:conf/nginx nginx.conf \
       :transform --stringparam=domain=two.example.com add-domain.xslq \
       :xsl:conf/to-nginx :to-text > new.conf
cat new.conf

# Adding it again changes nothing.
"$XMQ" :ixml:conf/nginx new.conf \
       :transform --stringparam=domain=two.example.com add-domain.xslq \
       :xsl:conf/to-nginx :to-text | cmp -s new.conf - && echo "two.example.com is already there."
rm -f new.conf
