<xsl:stylesheet version="3.0" xmlns:xsl="http://www.w3.org/1999/XSL/Transform">
<xsl:strip-space elements="*"/><xsl:param name="d" select="()"/>
<xsl:template match="/"><o uri="{replace(base-uri($d[. instance of node()]), '^file:.*/', '')}" n="{count($d)}"><xsl:copy-of select="$d"/></o></xsl:template></xsl:stylesheet>
