<xsl:package name="urn:greet" package-version="1.2" version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform" xmlns:g="urn:greet">
  <xsl:function name="g:hello" visibility="public"><xsl:param name="who"/><xsl:sequence select="'Hello ' || $who"/></xsl:function>
</xsl:package>
